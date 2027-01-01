project(
  'ctorwire',
  'cpp',
  version: '0.1.0',
  license: 'MIT',
  meson_version: '>=1.3.0',
  default_options: [
    'cpp_std=c++23',
    'warning_level=3',
    'werror=true',
    'b_lundef=true',
    'b_ndebug=if-release',
  ],
)

cpp = meson.get_compiler('cpp')

extra_warnings = []
if cpp.get_id() in ['clang', 'gcc']
  extra_warnings += cpp.get_supported_arguments([
    '-Wshadow',
    '-Wconversion',
    '-Wsign-conversion',
    '-Wold-style-cast',
    '-Wnon-virtual-dtor',
    '-Woverloaded-virtual',
    '-Wnull-dereference',
    '-Wdouble-promotion',
    '-Wformat=2',
    '-Wimplicit-fallthrough',
    '-Wextra-semi',
    '-Wcast-align',
    '-Wunused',
    '-Wpedantic',
  ])
endif

if extra_warnings.length() > 0
  add_project_arguments(extra_warnings, language: 'cpp')
endif

ctorwire_inc = include_directories('include')

ctorwire_dep = declare_dependency(
  include_directories: ctorwire_inc,
)

meson.override_dependency('ctorwire', ctorwire_dep)

install_headers(
  'include/ctorwire/config.hpp',
  'include/ctorwire/ctorwire.hpp',
  'include/ctorwire/describe.hpp',
  'include/ctorwire/error.hpp',
  'include/ctorwire/scope.hpp',
  subdir: 'ctorwire',
)

install_headers(
  'include/ctorwire/detail/binding.hpp',
  'include/ctorwire/detail/diagnostics.hpp',
  'include/ctorwire/detail/injector.hpp',
  'include/ctorwire/detail/lifetime.hpp',
  'include/ctorwire/detail/lookup.hpp',
  'include/ctorwire/detail/type_list.hpp',
  subdir: 'ctorwire/detail',
)

import('pkgconfig').generate(
  name: 'ctorwire',
  description: 'Constructor-first dependency injection library for C++23',
  url: 'https://github.com/kidoz/ctorwire',
  version: meson.project_version(),
  subdirs: ['.'],
)

# CMake import shim: installed at <prefix>/<libdir>/cmake/ctorwire/.
# libdir may have several components (lib/x86_64-linux-gnu). Count them so the
# generated file climbs back to the prefix instead of assuming exactly three ups.
cmake_install_dir = get_option('libdir') / 'cmake' / 'ctorwire'
cmake_ups = 2 # cmake/ctorwire
foreach part : get_option('libdir').split('/')
  if part != ''
    cmake_ups += 1
  endif
endforeach
prefix_rel = ''
foreach _unused : range(cmake_ups)
  prefix_rel += '../'
endforeach

cmake_config_data = configuration_data({
  'PACKAGE_VERSION': meson.project_version(),
  'INCLUDE_REL': get_option('includedir'),
  'PREFIX_REL': prefix_rel,
})

configure_file(
  input: 'cmake/ctorwireConfig.cmake.in',
  output: 'ctorwireConfig.cmake',
  configuration: cmake_config_data,
  install: true,
  install_dir: cmake_install_dir,
)

configure_file(
  input: 'cmake/ctorwireConfigVersion.cmake.in',
  output: 'ctorwireConfigVersion.cmake',
  configuration: cmake_config_data,
  install: true,
  install_dir: cmake_install_dir,
)

if get_option('build_tests')
  subdir('tests')
endif

if get_option('build_examples')
  subdir('examples')
endif

if get_option('enable_format_check')
  format_runner = files('scripts/check-format.sh')
  run_target('format-check', command: [format_runner])
endif

if get_option('enable_clang_tidy')
  python_for_tidy = import('python').find_installation('python3', required: true)
  tidy_runner = files('scripts/run-clang-tidy.py')
  run_target(
    'clang-tidy',
    command: [python_for_tidy, tidy_runner, meson.project_build_root()],
  )
endif
