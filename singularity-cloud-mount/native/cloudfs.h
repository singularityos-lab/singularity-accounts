#ifndef SINGULARITY_CLOUD_MOUNT_H
#define SINGULARITY_CLOUD_MOUNT_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    CM_OP_LOOKUP,
    CM_OP_GETATTR,
    CM_OP_SETATTR,
    CM_OP_OPENDIR,
    CM_OP_READDIR,
    CM_OP_RELEASEDIR,
    CM_OP_OPEN,
    CM_OP_READ,
    CM_OP_WRITE,
    CM_OP_FLUSH,
    CM_OP_FSYNC,
    CM_OP_RELEASE,
    CM_OP_CREATE,
    CM_OP_MKDIR,
    CM_OP_UNLINK,
    CM_OP_RMDIR,
    CM_OP_RENAME,
    CM_OP_STATFS,
    CM_OP_GETXATTR,
    CM_OP_SETXATTR,
    CM_OP_LISTXATTR,
    CM_OP_REMOVEXATTR
} CmOp;

typedef struct CmSession CmSession;
typedef struct CmRequest CmRequest;

#define CM_SET_ATTR_SIZE (1 << 3)

CmSession *cm_session_open(const char *mountpoint, const char *fsname);
int cm_session_descriptor(CmSession *session);
int cm_session_receive(CmSession *session);
CmRequest *cm_session_next(CmSession *session);
void cm_session_close(CmSession *session);

int cm_request_op(const CmRequest *request);
uint64_t cm_request_ino(const CmRequest *request);
uint64_t cm_request_parent(const CmRequest *request);
uint64_t cm_request_newparent(const CmRequest *request);
uint64_t cm_request_handle(const CmRequest *request);
int cm_request_has_handle(const CmRequest *request);
const char *cm_request_name(const CmRequest *request);
const char *cm_request_newname(const CmRequest *request);
uint64_t cm_request_size(const CmRequest *request);
int64_t cm_request_offset(const CmRequest *request);
int cm_request_flags(const CmRequest *request);
int cm_request_to_set(const CmRequest *request);
int64_t cm_request_attr_size(const CmRequest *request);
const char *cm_request_data_text(const CmRequest *request);
void cm_request_free(CmRequest *request);

void cm_attr_set(CmRequest *request, uint64_t ino, uint32_t mode, uint32_t nlink, int64_t size, int64_t mtime);

void cm_reply_err(CmRequest *request, int err);
void cm_reply_entry(CmRequest *request, double timeout);
void cm_reply_create(CmRequest *request, double timeout, uint64_t fh, int direct_io);
void cm_reply_attr(CmRequest *request, double timeout);
void cm_reply_open(CmRequest *request, uint64_t fh, int direct_io);
void cm_reply_write(CmRequest *request, uint64_t count);
void cm_reply_fd(CmRequest *request, int fd, uint64_t size, int64_t offset);
void cm_reply_text(CmRequest *request, const char *text);
void cm_reply_xattr_size(CmRequest *request, uint64_t size);
void cm_reply_statfs(CmRequest *request, uint64_t total, uint64_t free_bytes);

void cm_dir_begin(CmRequest *request);
int cm_dir_add(CmRequest *request, const char *name, uint64_t ino, uint32_t mode, int64_t next);
void cm_reply_dir(CmRequest *request);

int cm_unmount(const char *mountpoint);

int cm_file_open(const char *path, int writable);
int64_t cm_file_write(int fd, const CmRequest *request);
int cm_file_sync(int fd);
int cm_file_resize(int fd, int64_t size);
int cm_path_resize(const char *path, int64_t size);
void cm_file_close(int fd);

#endif
