#define _GNU_SOURCE
#define FUSE_USE_VERSION 35

#include "cloudfs.h"

#include <errno.h>
#include <fcntl.h>
#include <fuse3/fuse_lowlevel.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

struct CmSession {
    struct fuse_session *se;
    struct fuse_buf buf;
    CmRequest *first;
    CmRequest *last;
    int outstanding;
    int closed;
};

struct CmRequest {
    CmSession *session;
    CmRequest *next;
    fuse_req_t req;
    int replied;
    CmOp op;
    uint64_t ino;
    uint64_t parent;
    uint64_t newparent;
    uint64_t fh;
    int has_fh;
    char *name;
    char *newname;
    uint64_t size;
    int64_t offset;
    int flags;
    uint32_t mode;
    uint8_t *data;
    size_t data_len;
    int to_set;
    int64_t attr_size;
    struct stat attr;
    char *listing;
    size_t listed;
};

static void
destroy_when_idle(CmSession *s)
{
    if (!s->closed || s->outstanding > 0)
        return;
    fuse_session_destroy(s->se);
    free(s->buf.mem);
    free(s);
}

static CmRequest *
new_request(fuse_req_t req, CmOp op, fuse_ino_t ino)
{
    CmRequest *r = calloc(1, sizeof(*r));
    if (r == NULL) {
        fuse_reply_err(req, ENOMEM);
        return NULL;
    }
    r->session = fuse_req_userdata(req);
    r->session->outstanding++;
    r->req = req;
    r->op = op;
    r->ino = ino;
    return r;
}

static void
queue_request(CmRequest *r)
{
    CmSession *s = r->session;
    if (s->last != NULL)
        s->last->next = r;
    else
        s->first = r;
    s->last = r;
}

static void
keep_data(CmRequest *r, const void *data, size_t size)
{
    r->data = malloc(size + 1);
    if (r->data == NULL)
        return;
    memcpy(r->data, data, size);
    r->data[size] = 0;
    r->data_len = size;
}

static void
take_fi(CmRequest *r, struct fuse_file_info *fi)
{
    if (fi == NULL)
        return;
    r->fh = fi->fh;
    r->flags = fi->flags;
    r->has_fh = 1;
}

static int
claim(CmRequest *request)
{
    if (request->replied)
        return 0;
    request->replied = 1;
    return 1;
}

void
cm_request_free(CmRequest *request)
{
    CmSession *s = request->session;
    if (!request->replied)
        fuse_reply_err(request->req, EIO);
    free(request->name);
    free(request->newname);
    free(request->data);
    free(request->listing);
    free(request);
    s->outstanding--;
    destroy_when_idle(s);
}

int cm_request_op(const CmRequest *request) { return (int) request->op; }
uint64_t cm_request_ino(const CmRequest *request) { return request->ino; }
uint64_t cm_request_parent(const CmRequest *request) { return request->parent; }
uint64_t cm_request_newparent(const CmRequest *request) { return request->newparent; }
uint64_t cm_request_handle(const CmRequest *request) { return request->fh; }
int cm_request_has_handle(const CmRequest *request) { return request->has_fh; }
const char *cm_request_name(const CmRequest *request) { return request->name != NULL ? request->name : ""; }
const char *cm_request_newname(const CmRequest *request) { return request->newname != NULL ? request->newname : ""; }
uint64_t cm_request_size(const CmRequest *request) { return request->size; }
int64_t cm_request_offset(const CmRequest *request) { return request->offset; }
int cm_request_flags(const CmRequest *request) { return request->flags; }
int cm_request_to_set(const CmRequest *request) { return request->to_set; }
int64_t cm_request_attr_size(const CmRequest *request) { return request->attr_size; }
const char *cm_request_data_text(const CmRequest *request) { return request->data != NULL ? (const char *) request->data : ""; }

void
cm_attr_set(CmRequest *request, uint64_t ino, uint32_t mode, uint32_t nlink, int64_t size, int64_t mtime)
{
    struct stat *st = &request->attr;
    memset(st, 0, sizeof(*st));
    st->st_ino = ino;
    st->st_mode = mode;
    st->st_nlink = nlink;
    st->st_size = size;
    st->st_blocks = (size + 511) / 512;
    st->st_blksize = 4096;
    st->st_uid = getuid();
    st->st_gid = getgid();
    st->st_mtim.tv_sec = mtime;
    st->st_ctim.tv_sec = mtime;
    st->st_atim.tv_sec = mtime;
}

void
cm_reply_err(CmRequest *request, int err)
{
    if (claim(request))
        fuse_reply_err(request->req, err);
}

static void
fill_entry(struct fuse_entry_param *e, const CmRequest *request, double timeout)
{
    memset(e, 0, sizeof(*e));
    e->ino = request->attr.st_ino;
    e->attr_timeout = timeout;
    e->entry_timeout = timeout;
    e->attr = request->attr;
}

static void
fill_file(struct fuse_file_info *fi, const CmRequest *request, uint64_t fh, int direct_io)
{
    memset(fi, 0, sizeof(*fi));
    fi->flags = request->flags;
    fi->fh = fh;
    fi->direct_io = direct_io ? 1 : 0;
}

void
cm_reply_entry(CmRequest *request, double timeout)
{
    struct fuse_entry_param e;
    if (!claim(request))
        return;
    fill_entry(&e, request, timeout);
    fuse_reply_entry(request->req, &e);
}

void
cm_reply_create(CmRequest *request, double timeout, uint64_t fh, int direct_io)
{
    struct fuse_entry_param e;
    struct fuse_file_info fi;
    if (!claim(request))
        return;
    fill_entry(&e, request, timeout);
    fill_file(&fi, request, fh, direct_io);
    fuse_reply_create(request->req, &e, &fi);
}

void
cm_reply_attr(CmRequest *request, double timeout)
{
    if (claim(request))
        fuse_reply_attr(request->req, &request->attr, timeout);
}

void
cm_reply_open(CmRequest *request, uint64_t fh, int direct_io)
{
    struct fuse_file_info fi;
    if (!claim(request))
        return;
    fill_file(&fi, request, fh, direct_io);
    fuse_reply_open(request->req, &fi);
}

void
cm_reply_write(CmRequest *request, uint64_t count)
{
    if (claim(request))
        fuse_reply_write(request->req, count);
}

void
cm_reply_fd(CmRequest *request, int fd, uint64_t size, int64_t offset)
{
    struct fuse_bufvec bv = FUSE_BUFVEC_INIT(size);
    if (!claim(request))
        return;
    bv.buf[0].flags = FUSE_BUF_IS_FD | FUSE_BUF_FD_SEEK;
    bv.buf[0].fd = fd;
    bv.buf[0].pos = offset;
    fuse_reply_data(request->req, &bv, FUSE_BUF_SPLICE_MOVE);
}

void
cm_reply_text(CmRequest *request, const char *text)
{
    if (claim(request))
        fuse_reply_buf(request->req, text, strlen(text));
}

void
cm_reply_xattr_size(CmRequest *request, uint64_t size)
{
    if (claim(request))
        fuse_reply_xattr(request->req, size);
}

void
cm_reply_statfs(CmRequest *request, uint64_t total, uint64_t free_bytes)
{
    struct statvfs st;
    if (!claim(request))
        return;
    memset(&st, 0, sizeof(st));
    st.f_bsize = 4096;
    st.f_frsize = 4096;
    st.f_blocks = total / 4096;
    st.f_bfree = free_bytes / 4096;
    st.f_bavail = free_bytes / 4096;
    st.f_files = 1000000;
    st.f_ffree = 1000000;
    st.f_favail = 1000000;
    st.f_namemax = 255;
    fuse_reply_statfs(request->req, &st);
}

void
cm_dir_begin(CmRequest *request)
{
    free(request->listing);
    request->listing = calloc(1, request->size > 0 ? request->size : 1);
    request->listed = 0;
}

int
cm_dir_add(CmRequest *request, const char *name, uint64_t ino, uint32_t mode, int64_t next)
{
    struct stat st;
    size_t room;
    size_t len;
    if (request->listing == NULL)
        return 0;
    memset(&st, 0, sizeof(st));
    st.st_ino = ino;
    st.st_mode = mode;
    room = request->size - request->listed;
    len = fuse_add_direntry(request->req, request->listing + request->listed, room, name, &st, next);
    if (len > room)
        return 0;
    request->listed += len;
    return 1;
}

void
cm_reply_dir(CmRequest *request)
{
    if (!claim(request))
        return;
    if (request->listing == NULL)
        fuse_reply_err(request->req, ENOMEM);
    else
        fuse_reply_buf(request->req, request->listing, request->listed);
}

static void
ll_init(void *userdata, struct fuse_conn_info *conn)
{
    (void)userdata;
    fuse_set_feature_flag(conn, FUSE_CAP_ATOMIC_O_TRUNC);
}

static void
ll_lookup(fuse_req_t req, fuse_ino_t parent, const char *name)
{
    CmRequest *r = new_request(req, CM_OP_LOOKUP, 0);
    if (r == NULL)
        return;
    r->parent = parent;
    r->name = strdup(name);
    queue_request(r);
}

static void
ll_forget(fuse_req_t req, fuse_ino_t ino, uint64_t nlookup)
{
    (void)ino;
    (void)nlookup;
    fuse_reply_none(req);
}

static void
ll_forget_multi(fuse_req_t req, size_t count, struct fuse_forget_data *forgets)
{
    (void)count;
    (void)forgets;
    fuse_reply_none(req);
}

static void
ll_getattr(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi)
{
    CmRequest *r = new_request(req, CM_OP_GETATTR, ino);
    if (r == NULL)
        return;
    take_fi(r, fi);
    queue_request(r);
}

static void
ll_setattr(fuse_req_t req, fuse_ino_t ino, struct stat *attr, int to_set, struct fuse_file_info *fi)
{
    CmRequest *r = new_request(req, CM_OP_SETATTR, ino);
    if (r == NULL)
        return;
    take_fi(r, fi);
    r->to_set = to_set;
    r->attr_size = attr->st_size;
    r->mode = attr->st_mode;
    queue_request(r);
}

static void
ll_opendir(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi)
{
    CmRequest *r = new_request(req, CM_OP_OPENDIR, ino);
    if (r == NULL)
        return;
    take_fi(r, fi);
    queue_request(r);
}

static void
ll_readdir(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi)
{
    CmRequest *r = new_request(req, CM_OP_READDIR, ino);
    if (r == NULL)
        return;
    take_fi(r, fi);
    r->size = size;
    r->offset = off;
    queue_request(r);
}

static void
ll_releasedir(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi)
{
    CmRequest *r = new_request(req, CM_OP_RELEASEDIR, ino);
    if (r == NULL)
        return;
    take_fi(r, fi);
    queue_request(r);
}

static void
ll_open(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi)
{
    CmRequest *r = new_request(req, CM_OP_OPEN, ino);
    if (r == NULL)
        return;
    take_fi(r, fi);
    queue_request(r);
}

static void
ll_read(fuse_req_t req, fuse_ino_t ino, size_t size, off_t off, struct fuse_file_info *fi)
{
    CmRequest *r = new_request(req, CM_OP_READ, ino);
    if (r == NULL)
        return;
    take_fi(r, fi);
    r->size = size;
    r->offset = off;
    queue_request(r);
}

static void
ll_write(fuse_req_t req, fuse_ino_t ino, const char *buf, size_t size, off_t off, struct fuse_file_info *fi)
{
    CmRequest *r = new_request(req, CM_OP_WRITE, ino);
    if (r == NULL)
        return;
    take_fi(r, fi);
    keep_data(r, buf, size);
    r->offset = off;
    queue_request(r);
}

static void
ll_flush(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi)
{
    CmRequest *r = new_request(req, CM_OP_FLUSH, ino);
    if (r == NULL)
        return;
    take_fi(r, fi);
    queue_request(r);
}

static void
ll_fsync(fuse_req_t req, fuse_ino_t ino, int datasync, struct fuse_file_info *fi)
{
    (void)datasync;
    CmRequest *r = new_request(req, CM_OP_FSYNC, ino);
    if (r == NULL)
        return;
    take_fi(r, fi);
    queue_request(r);
}

static void
ll_release(fuse_req_t req, fuse_ino_t ino, struct fuse_file_info *fi)
{
    CmRequest *r = new_request(req, CM_OP_RELEASE, ino);
    if (r == NULL)
        return;
    take_fi(r, fi);
    queue_request(r);
}

static void
ll_create(fuse_req_t req, fuse_ino_t parent, const char *name, mode_t mode, struct fuse_file_info *fi)
{
    CmRequest *r = new_request(req, CM_OP_CREATE, 0);
    if (r == NULL)
        return;
    take_fi(r, fi);
    r->parent = parent;
    r->name = strdup(name);
    r->mode = mode;
    queue_request(r);
}

static void
ll_mkdir(fuse_req_t req, fuse_ino_t parent, const char *name, mode_t mode)
{
    CmRequest *r = new_request(req, CM_OP_MKDIR, 0);
    if (r == NULL)
        return;
    r->parent = parent;
    r->name = strdup(name);
    r->mode = mode;
    queue_request(r);
}

static void
ll_unlink(fuse_req_t req, fuse_ino_t parent, const char *name)
{
    CmRequest *r = new_request(req, CM_OP_UNLINK, 0);
    if (r == NULL)
        return;
    r->parent = parent;
    r->name = strdup(name);
    queue_request(r);
}

static void
ll_rmdir(fuse_req_t req, fuse_ino_t parent, const char *name)
{
    CmRequest *r = new_request(req, CM_OP_RMDIR, 0);
    if (r == NULL)
        return;
    r->parent = parent;
    r->name = strdup(name);
    queue_request(r);
}

static void
ll_rename(fuse_req_t req, fuse_ino_t parent, const char *name, fuse_ino_t newparent, const char *newname, unsigned int flags)
{
    CmRequest *r = new_request(req, CM_OP_RENAME, 0);
    if (r == NULL)
        return;
    r->parent = parent;
    r->name = strdup(name);
    r->newparent = newparent;
    r->newname = strdup(newname);
    r->flags = (int) flags;
    queue_request(r);
}

static void
ll_statfs(fuse_req_t req, fuse_ino_t ino)
{
    CmRequest *r = new_request(req, CM_OP_STATFS, ino);
    if (r == NULL)
        return;
    queue_request(r);
}

static void
ll_getxattr(fuse_req_t req, fuse_ino_t ino, const char *name, size_t size)
{
    CmRequest *r = new_request(req, CM_OP_GETXATTR, ino);
    if (r == NULL)
        return;
    r->name = strdup(name);
    r->size = size;
    queue_request(r);
}

static void
ll_setxattr(fuse_req_t req, fuse_ino_t ino, const char *name, const char *value, size_t size, int flags)
{
    CmRequest *r = new_request(req, CM_OP_SETXATTR, ino);
    if (r == NULL)
        return;
    r->name = strdup(name);
    keep_data(r, value, size);
    r->flags = flags;
    queue_request(r);
}

static void
ll_listxattr(fuse_req_t req, fuse_ino_t ino, size_t size)
{
    CmRequest *r = new_request(req, CM_OP_LISTXATTR, ino);
    if (r == NULL)
        return;
    r->size = size;
    queue_request(r);
}

static void
ll_removexattr(fuse_req_t req, fuse_ino_t ino, const char *name)
{
    CmRequest *r = new_request(req, CM_OP_REMOVEXATTR, ino);
    if (r == NULL)
        return;
    r->name = strdup(name);
    queue_request(r);
}

static const struct fuse_lowlevel_ops cm_ops = {
    .init = ll_init,
    .lookup = ll_lookup,
    .forget = ll_forget,
    .forget_multi = ll_forget_multi,
    .getattr = ll_getattr,
    .setattr = ll_setattr,
    .opendir = ll_opendir,
    .readdir = ll_readdir,
    .releasedir = ll_releasedir,
    .open = ll_open,
    .read = ll_read,
    .write = ll_write,
    .flush = ll_flush,
    .fsync = ll_fsync,
    .release = ll_release,
    .create = ll_create,
    .mkdir = ll_mkdir,
    .unlink = ll_unlink,
    .rmdir = ll_rmdir,
    .rename = ll_rename,
    .statfs = ll_statfs,
    .getxattr = ll_getxattr,
    .setxattr = ll_setxattr,
    .listxattr = ll_listxattr,
    .removexattr = ll_removexattr,
};

CmSession *
cm_session_open(const char *mountpoint, const char *fsname)
{
    CmSession *s = calloc(1, sizeof(*s));
    char *opts = NULL;
    int fd;
    if (s == NULL)
        return NULL;
    if (asprintf(&opts, "fsname=%s,subtype=singularity-cloud,default_permissions,auto_unmount", fsname) < 0) {
        free(s);
        return NULL;
    }
    char *argv[] = { (char *) "singularity-cloud-mount", (char *) "-o", opts, NULL };
    struct fuse_args args = FUSE_ARGS_INIT(3, argv);
    s->se = fuse_session_new(&args, &cm_ops, sizeof(cm_ops), s);
    fuse_opt_free_args(&args);
    free(opts);
    if (s->se == NULL) {
        free(s);
        errno = EINVAL;
        return NULL;
    }
    if (fuse_session_mount(s->se, mountpoint) != 0) {
        fuse_session_destroy(s->se);
        free(s);
        errno = 0;
        return NULL;
    }
    fd = fuse_session_fd(s->se);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    return s;
}

int
cm_session_descriptor(CmSession *session)
{
    return fuse_session_fd(session->se);
}

int
cm_session_receive(CmSession *session)
{
    int res;
    do
        res = fuse_session_receive_buf(session->se, &session->buf);
    while (res == -EINTR);
    if (res == -EAGAIN)
        return 0;
    if (res <= 0)
        return -1;
    fuse_session_process_buf(session->se, &session->buf);
    return fuse_session_exited(session->se) ? -1 : 1;
}

CmRequest *
cm_session_next(CmSession *session)
{
    CmRequest *r = session->first;
    if (r == NULL)
        return NULL;
    session->first = r->next;
    if (session->first == NULL)
        session->last = NULL;
    r->next = NULL;
    return r;
}

void
cm_session_close(CmSession *session)
{
    CmRequest *r;
    session->outstanding++;
    while ((r = cm_session_next(session)) != NULL)
        cm_request_free(r);
    fuse_session_unmount(session->se);
    session->closed = 1;
    session->outstanding--;
    destroy_when_idle(session);
}

int
cm_unmount(const char *mountpoint)
{
    char *argv[] = { (char *) "fusermount3", (char *) "-u", (char *) "-z", (char *) "-q", (char *) mountpoint, NULL };
    posix_spawn_file_actions_t actions;
    pid_t child;
    int status = 0;
    int failed;
    if (posix_spawn_file_actions_init(&actions) != 0)
        return 0;
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    failed = posix_spawnp(&child, argv[0], &actions, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    if (failed != 0)
        return 0;
    while (waitpid(child, &status, 0) < 0)
        if (errno != EINTR)
            return 0;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int
cm_file_open(const char *path, int writable)
{
    int fd = open(path, (writable ? O_RDWR : O_RDONLY) | O_CLOEXEC);
    return fd < 0 ? -errno : fd;
}

int64_t
cm_file_write(int fd, const CmRequest *request)
{
    ssize_t n = pwrite(fd, request->data, request->data_len, request->offset);
    return n < 0 ? -errno : n;
}

int cm_file_sync(int fd) { return fsync(fd) < 0 ? -errno : 0; }

int cm_file_resize(int fd, int64_t size) { return ftruncate(fd, size) < 0 ? -errno : 0; }

int cm_path_resize(const char *path, int64_t size) { return truncate(path, size) < 0 ? -errno : 0; }

void cm_file_close(int fd) { close(fd); }
