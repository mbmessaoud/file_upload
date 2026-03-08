project('upload_manager', 'c',
  version : '1.0'
)

# dependencies – use pkg-config
microhttpd = dependency('libmicrohttpd', required : true, method : 'pkg-config')

curl = dependency('libcurl', required : true, method : 'pkg-config')

executable('upload_manager',
  'upload_manager.c',
  dependencies : [microhttpd, curl],
  install : true,
  install_dir : 'bin',
  c_args : ['-Wall', '-Wextra']
)

# install lighttpd configuration files directly into /etc/lighttpd
# WARNING: this will write to a system directory during "ninja install".
# use with care; you may prefer to set -Dprefix=/ when configuring if you
# want to respect Meson's prefix logic.
install_subdir(meson.project_source_root() / '../lighttpd_conf',
               install_dir : '/etc/lighttpd')
