test_stereoscopy = executable('test-stereoscopy',
  [files('test-stereoscopy.c'),
   meson.project_source_root() / 'hw/xbox/nv2a/pgraph/glsl/vsh-prog.c',
   meson.project_source_root() / 'ui/xemu-stereo.c', xemu_config],
  dependencies: [qemuutil], build_by_default: false)

stereo_test_env = environment()
if host_os == 'darwin'
  stereo_arch = host_machine.cpu() == 'aarch64' ? 'arm64' : host_machine.cpu()
  stereo_test_env.prepend('DYLD_LIBRARY_PATH', meson.project_source_root() / 'macos-libs' / stereo_arch / 'opt/local/lib')
endif

test('test-stereoscopy', test_stereoscopy, args: ['--tap', '-k'],
     protocol: 'tap', env: stereo_test_env, suite: ['xbox'])
xbox_test_exes += test_stereoscopy

test_stereo_overlay = executable('test-stereo-overlay',
  [files('test-overlay.cc'),
   meson.project_source_root() / 'ui/xui/stereo-overlay.cc',
   meson.project_source_root() / 'ui/xemu-stereo.c', xemu_config],
  dependencies: [qemuutil, imgui, implot, sdl, opengl, genconfig, tomlplusplus],
  include_directories: [include_directories('../../../ui/thirdparty/stb_image')],
  build_by_default: false)
test('test-stereo-overlay', test_stereo_overlay,
     env: stereo_test_env, suite: ['xbox'])
xbox_test_exes += test_stereo_overlay

# Opt-in: needs a GPU and a desktop GL context, unlike the dummy overlay test.
test_downsampling = executable('test-downsampling',
  files('test-downsampling.cc'),
  dependencies: [qemuutil, sdl, opengl], build_by_default: false)
test('test-downsampling', test_downsampling,
     args: [meson.project_source_root() / 'hw/xbox/nv2a/pgraph/vk/downsample.frag'],
     env: stereo_test_env, suite: ['xbox'])
xbox_test_exes += test_downsampling
