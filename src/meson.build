project('upload_manager', 'c',
  version : '1.0'
)

# dependencies – use pkg-config
microhttpd = dependency('libmicrohttpd', required : true, method : 'pkg-config')

curl = dependency('libcurl', required : true, method : 'pkg-config')

upload_manager = executable('upload_manager',
  'upload_manager.c',
  dependencies : [microhttpd, curl],
  install : true,
  install_dir : 'bin',
  c_args : ['-Wall', '-Wextra']
)


test_script = meson.project_source_root() / '../tests/run_tests.sh'

test_target = custom_target(
  'run-tests',
  output: 'run-tests',
  command: [
    'sh', '-c',
    '"' + test_script + '"',
  ],
  depends: [
    upload_manager,
  ],
  build_always_stale: true,
)
