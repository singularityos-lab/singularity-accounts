project('singularity-accounts', 'c',
  version: '0.1.0',
  meson_version: '>= 0.59.0'
)

add_project_arguments('-DGETTEXT_PACKAGE="singularity-accounts"', language: 'c')

foundation_binary_dir = get_option('foundation_binary_dir')
programs = ['singularity-accounts', 'singularity-accounts-signin']

fs = import('fs')
if foundation_binary_dir != ''
  mounts = fs.is_file(foundation_binary_dir / 'singularity-cloud-mount')
else
  mounts = dependency('fuse3', version: '>= 3.10', required: false).found()
endif
if mounts
  programs += 'singularity-cloud-mount'
endif
python3 = find_program('python3')
oauth_clients_file = get_option('oauth_clients_file')

if get_option('legacy_vala')
  add_languages('vala', native: false)
  glib_dep   = dependency('glib-2.0')
  gio_dep    = dependency('gio-2.0')
  json_dep   = dependency('json-glib-1.0')
  soup_dep   = dependency('libsoup-3.0')
  secret_dep = dependency('libsecret-1')
  gee_dep    = dependency('gee-0.8')

  if oauth_clients_file != '' and fs.is_file(oauth_clients_file)
    build_config_vala = configure_file(
      input: oauth_clients_file,
      output: 'build_config.vala',
      command: [python3, files('legacy/src/gen_build_config.py'), '@INPUT@', '@OUTPUT@'],
    )
  else
    build_config_vala = configure_file(
      output: 'build_config.vala',
      command: [python3, files('legacy/src/gen_build_config.py'), '@OUTPUT@'],
    )
  endif

  core_sources = [build_config_vala] + files(
    'legacy/src/errors.vala',
    'legacy/src/records.vala',
    'legacy/src/oauth.vala',
    'legacy/src/redirect.vala',
    'legacy/src/probe.vala',
    'legacy/src/providers.vala',
  )

  executable('singularity-accounts',
    core_sources + files(
      'legacy/src/secrets.vala',
      'legacy/src/flows.vala',
      'legacy/src/media_providers.vala',
      'legacy/src/service.vala',
      'legacy/src/main.vala',
    ),
    dependencies: [glib_dep, gio_dep, json_dep, soup_dep, secret_dep, gee_dep],
    c_args: ['-DG_LOG_DOMAIN="singularity-accounts"'],
    install: true,
    install_dir: get_option('libexecdir'),
  )

  webview_dep = dependency('sit-web-view', required: false)
  gtk_dep = dependency('sit-1', required: false)
  if webview_dep.found() and gtk_dep.found()
    libsingularity_dep = dependency('singularity-1.0', fallback: ['libsingularity', 'libsingularity_dep'])
    executable('singularity-accounts-signin',
      files('legacy/src/errors.vala', 'legacy/src/redirect.vala', 'legacy/signin/signin.vala'),
      dependencies: [glib_dep, gio_dep, gtk_dep, webview_dep, gee_dep, libsingularity_dep],
      vala_args: ['--vapidir=' + meson.global_build_root() / 'subprojects' / 'libsingularity'],
      c_args: ['-DG_LOG_DOMAIN="singularity-accounts-signin"'],
      install: true,
      install_dir: get_option('libexecdir'),
    )
  endif

  fuse_dep = dependency('fuse3', version: '>= 3.10', required: false)
  mount_gtk_dep = dependency('sit-1', required: false)
  if fuse_dep.found() and mount_gtk_dep.found()
    mount_lib_dep = dependency('singularity-1.0', fallback: ['libsingularity', 'libsingularity_dep'])
    posix_dep = meson.get_compiler('vala').find_library('posix')
    mount_vala_args = ['--vapidir=' + meson.current_source_dir() / 'legacy' / 'mount', '--pkg=cloudfs',
      '--vapidir=' + meson.global_build_root() / 'subprojects' / 'libsingularity']
    mount_core = files('legacy/mount/names.vala', 'legacy/mount/nodes.vala', 'legacy/mount/cache.vala')
    cloudfs_lib = static_library('cloudfs', 'legacy/mount/cloudfs.c',
      dependencies: [glib_dep, gio_dep, fuse_dep],
    )
    executable('singularity-cloud-mount',
      mount_core + files('legacy/mount/drive_fs.vala', 'legacy/mount/service.vala', 'legacy/mount/main.vala'),
      dependencies: [glib_dep, gio_dep, json_dep, soup_dep, gee_dep, posix_dep, mount_lib_dep],
      link_with: cloudfs_lib,
      vala_args: mount_vala_args,
      include_directories: include_directories('legacy/mount'),
      c_args: ['-DG_LOG_DOMAIN="singularity-cloud-mount"'],
      install: true,
      install_dir: get_option('libexecdir'),
    )
    cloud_mount_test = executable('cloud-mount-test',
      mount_core + files('legacy/tests/mount_test.vala'),
      dependencies: [glib_dep, gio_dep, json_dep, soup_dep, gee_dep, posix_dep, mount_lib_dep],
      vala_args: mount_vala_args,
    )
    test('cloud-mount', cloud_mount_test)
  endif

  accounts_daemon_test = executable('accounts-daemon-test',
    core_sources + files('legacy/src/flows.vala', 'legacy/src/media_providers.vala', 'legacy/src/secrets.vala', 'legacy/src/service.vala', 'legacy/tests/daemon_test.vala'),
    dependencies: [glib_dep, gio_dep, json_dep, soup_dep, secret_dep, gee_dep],
  )
  test('accounts-daemon', accounts_daemon_test, env: ['TMPDIR=' + meson.current_build_dir(), 'GIO_USE_PROXY_RESOLVER=dummy',
    'XDG_CONFIG_HOME=' + meson.current_build_dir() / 'test-config',
    'XDG_DATA_DIRS=' + meson.current_build_dir() / 'test-data',
    'ACCOUNTS_TEST_DATA=' + meson.current_build_dir() / 'test-data'])
elif foundation_binary_dir == ''
  foundationc = find_program('foundationc')
  clients_script = files('tools/gen_build_clients.py')
  if oauth_clients_file != '' and fs.is_file(oauth_clients_file)
    configure_file(
      input: oauth_clients_file,
      output: 'singularity_accounts_clients.h',
      command: [python3, clients_script, '@INPUT@', '@OUTPUT@'],
    )
  else
    configure_file(
      output: 'singularity_accounts_clients.h',
      command: [python3, clients_script, '@OUTPUT@'],
    )
  endif
  header_packages = ['gobject-2.0']
  if mounts
    header_packages += 'fuse3'
  endif
  headers = run_command(['pkg-config', '--cflags-only-I'] + header_packages,
    check: true).stdout().strip()
  build_env = environment()
  build_env.prepend('CPATH', meson.current_build_dir() + ':' + headers.replace('-I', '').replace(' ', ':'))
  foreach program : programs
    run_command('foundation', 'package', 'prepare', meson.current_source_dir(), check: true)
    custom_target(program,
      output: program,
      command: [foundationc, 'build', meson.current_source_dir() / program,
                '--backend', 'llvm', '--native-link', 'sinty-system-core', '-o', '@OUTPUT@'],
      env: build_env,
      build_always_stale: true,
      build_by_default: true,
      install: true,
      install_dir: get_option('libexecdir')
    )
  endforeach
else
  foreach program : programs
    install_data(foundation_binary_dir / program,
      install_mode: 'rwxr-xr-x',
      install_dir: get_option('libexecdir')
    )
  endforeach
endif

i18n = import('i18n')
subdir('po')

install_data('data/dev.sinty.AccountsSignIn.desktop', install_dir: get_option('datadir') / 'applications')

mount_conf = configuration_data()
mount_conf.set('libexecdir', get_option('prefix') / get_option('libexecdir'))
configure_file(
  input: 'data/dev.sinty.CloudMount.service.in',
  output: 'dev.sinty.CloudMount.service',
  configuration: mount_conf,
  install: true,
  install_dir: get_option('datadir') / 'dbus-1' / 'services',
)
configure_file(
  input: 'data/dev.sinty.CloudMount.desktop.in',
  output: 'dev.sinty.CloudMount.desktop',
  configuration: mount_conf,
  install: true,
  install_dir: get_option('sysconfdir') / 'xdg' / 'autostart',
)

service_conf = configuration_data()
service_conf.set('libexecdir', get_option('prefix') / get_option('libexecdir'))
configure_file(
  input: 'data/dev.sinty.Accounts.service.in',
  output: 'dev.sinty.Accounts.service',
  configuration: service_conf,
  install: true,
  install_dir: get_option('datadir') / 'dbus-1' / 'services',
)

install_data(files(
    'data/icons/singularity-account-media-server.svg',
    'data/icons/singularity-account-media-server-symbolic.svg',
    'data/icons/singularity-account-listening.svg',
    'data/icons/singularity-account-listening-symbolic.svg',
    'data/icons/singularity-account-music-service.svg',
    'data/icons/singularity-account-music-service-symbolic.svg',
  ),
  install_dir: get_option('datadir') / 'icons' / 'hicolor' / 'scalable' / 'apps')

iride = find_program('iride', required: get_option('iride'))
if iride.found()
  custom_target('iride-icon-singularity-account-listening',
    input: 'data/icons/iride/singularity-account-listening/iride.json',
    output: 'singularity-account-listening.iride',
    depend_files: files(
      'data/icons/iride/singularity-account-listening/layers/000.svg',
      'data/icons/iride/singularity-account-listening/layers/001.svg',
    ),
    command: [iride, 'build', meson.current_source_dir() / 'data' / 'icons' / 'iride' / 'singularity-account-listening', '@OUTPUT@'],
    install: true,
    install_dir: get_option('datadir') / 'icons' / 'hicolor' / 'scalable' / 'apps'
  )
endif

if iride.found()
  custom_target('iride-icon-singularity-account-media-server',
    input: 'data/icons/iride/singularity-account-media-server/iride.json',
    output: 'singularity-account-media-server.iride',
    depend_files: files(
      'data/icons/iride/singularity-account-media-server/layers/000.svg',
      'data/icons/iride/singularity-account-media-server/layers/001.svg',
      'data/icons/iride/singularity-account-media-server/layers/parte-0.svg',
      'data/icons/iride/singularity-account-media-server/layers/parte-1.svg',
      'data/icons/iride/singularity-account-media-server/layers/parte-2.svg',
      'data/icons/iride/singularity-account-media-server/layers/parte-3.svg',
    ),
    command: [iride, 'build', meson.current_source_dir() / 'data' / 'icons' / 'iride' / 'singularity-account-media-server', '@OUTPUT@'],
    install: true,
    install_dir: get_option('datadir') / 'icons' / 'hicolor' / 'scalable' / 'apps'
  )
endif

if iride.found()
  custom_target('iride-icon-singularity-account-music-service',
    input: 'data/icons/iride/singularity-account-music-service/iride.json',
    output: 'singularity-account-music-service.iride',
    depend_files: files(
      'data/icons/iride/singularity-account-music-service/layers/000.svg',
    ),
    command: [iride, 'build', meson.current_source_dir() / 'data' / 'icons' / 'iride' / 'singularity-account-music-service', '@OUTPUT@'],
    install: true,
    install_dir: get_option('datadir') / 'icons' / 'hicolor' / 'scalable' / 'apps'
  )
endif

install_subdir('guide/C',
  install_dir: get_option('datadir') / 'singularity' / 'help'
)
