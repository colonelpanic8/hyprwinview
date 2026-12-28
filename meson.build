project('hyprtasking', 'cpp',
  version: '0.1',
  default_options: ['buildtype=debug'],
  meson_version: '>= 1.1'
)

cpp_compiler = meson.get_compiler('cpp')
if cpp_compiler.has_argument('-std=c++23')
  cpp_standard = 'c++23'
  add_global_arguments('-std=' + cpp_standard, language: 'cpp')
elif cpp_compiler.has_argument('-std=c++2b')
  cpp_standard = 'c++2b'
  add_global_arguments('-std=' + cpp_standard, language: 'cpp')
else
  error('Could not configure current C++ compiler (' + cpp_compiler.get_id() + ' ' + cpp_compiler.version() + ') with required C++ standard (C++23)')
endif

add_project_arguments(
  [
    '-Wno-narrowing', '-shared', '-fPIC', '--no-gnu-unique'
  ],
  language: 'cpp')

src = files(
  'src/input.cpp',
  'src/layout/grid.cpp',
  'src/layout/layout_base.cpp',
  'src/layout/linear.cpp',
  'src/main.cpp',
  'src/manager.cpp',
  'src/overview.cpp',
  'src/pass/pass_element.cpp',
  'src/render.cpp',
)

incdir = []
dependencies = [
  dependency('pixman-1'),
  dependency('libdrm'),
  dependency('pangocairo'),
  dependency('libinput'),
  dependency('libudev'),
  dependency('wayland-server'),
  dependency('xkbcommon'),
]

if get_option('local_include')
  incdir += include_directories('include')
  incdir += include_directories('include/hyprland/protocols')
else
  hyprland_dep = dependency('hyprland')
  dependencies += hyprland_dep

  # The Hyprland pkg-config headers can retain the dependency versions from
  # the build that produced them.  The plugin ABI hash, however, must match
  # the versions used by the running compositor.  Keep the version macros in
  # PluginAPI.hpp aligned with the dependencies used for this build.
  aquamarine_dep = dependency('aquamarine')
  hyprutils_dep = dependency('hyprutils')
  hyprcursor_dep = dependency('hyprcursor')
  hyprgraphics_dep = dependency('hyprgraphics')
  hyprlang_dep = dependency('hyprlang')

  aquamarine_version = aquamarine_dep.version().split('.')
  compat_config = configuration_data()
  compat_config.set('AQUAMARINE_VERSION', aquamarine_dep.version())
  compat_config.set('AQUAMARINE_VERSION_MAJOR', aquamarine_version[0])
  compat_config.set('AQUAMARINE_VERSION_MINOR', aquamarine_version[1])
  compat_config.set('AQUAMARINE_VERSION_PATCH', aquamarine_version[2])
  compat_config.set('HYPRLANG_VERSION', hyprlang_dep.version())
  compat_config.set('HYPRUTILS_VERSION', hyprutils_dep.version())
  compat_config.set('HYPRCURSOR_VERSION', hyprcursor_dep.version())
  compat_config.set('HYPRGRAPHICS_VERSION', hyprgraphics_dep.version())

  compat_header = configure_file(
    input: 'src/hyprland-version-compat.hpp.in',
    output: 'hyprland-version-compat.hpp',
    configuration: compat_config
  )
  add_project_arguments(
    '-include',
    join_paths(meson.current_build_dir(), 'hyprland-version-compat.hpp'),
    language: 'cpp'
  )
endif

shared_module(meson.project_name(), src,
  dependencies: dependencies,
  install: true,
  include_directories: incdir
)

# The handler fixture compiles and runs a local binary; it has no cross-build wrapper.
python = find_program('python3', required: false)
if python.found() and not meson.is_cross_build() and not get_option('local_include')
  test('overview-handlers', python,
    args: files('tests/handlers.py') + ['--standard=' + cpp_standard, '--'] + cpp_compiler.cmd_array()
  )
endif

test('workspace-limits', executable('workspace-limits', 'tests/workspace_limits.cpp',
  build_by_default: false))
test('grid-slots', executable('grid-slots', 'tests/grid_slots.cpp', build_by_default: false))

if not get_option('local_include')
  test('overview-geometry', executable('overview-geometry', 'tests/geometry.cc',
    dependencies: hyprutils_dep, build_by_default: false))
endif

test('tile-window-visibility', executable('tile-window-visibility',
  'tests/tile_window_visibility_test.cpp', build_by_default: false))
test('radius-scale', executable('radius-scale', 'tests/radius_scale_test.cpp',
  cpp_args: ['-UNDEBUG'], build_by_default: false))
test('linear-metrics', executable('linear-metrics', 'tests/linear_metrics.cpp',
  cpp_args: ['-UNDEBUG'], build_by_default: false))
test('selection-outline', executable('selection-outline', 'tests/selection_outline_test.cc',
  cpp_args: ['-UNDEBUG'], build_by_default: false))
test('layer-scroll', executable('layer-scroll', 'tests/layer_scroll.cpp',
  cpp_args: ['-UNDEBUG'], build_by_default: false))
