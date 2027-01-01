catch2_dep = dependency(
  'catch2-with-main',
  version: '>=3.4.0',
  default_options: ['tests=false', 'install=false'],
)

test_sources = [
  'test_basic.cpp',
  'test_interface_binding.cpp',
  'test_singleton.cpp',
  'test_transient.cpp',
  'test_factory.cpp',
  'test_instance.cpp',
  'test_try_resolve.cpp',
  'test_scoped.cpp',
  'test_to_ref.cpp',
  'test_thread_safety.cpp',
  'test_child_injector.cpp',
  'test_logger.cpp',
  'test_multi_binding.cpp',
  'test_named_binding.cpp',
  'test_resolve_or.cpp',
  'test_bind_one_of.cpp',
  'test_describe.cpp',
  'test_allocator.cpp',
  'test_unique_ptr.cpp',
  'test_weak_ptr.cpp',
  'test_resolve_filtered.cpp',
  'test_render.cpp',
  'test_memoized_factory.cpp',
  'test_diagnostics.cpp',
]

foreach src : test_sources
  name = src.split('.')[0]
  exe = executable(
    name,
    src,
    dependencies: [ctorwire_dep, catch2_dep],
  )
  test(name, exe, protocol: 'tap', args: ['--reporter', 'tap'])
endforeach

# Synthetic TU that exercises every public header so clang-tidy sees them.
executable(
  'header_tidy_probe',
  'header_tidy/header_tidy.cpp',
  dependencies: [ctorwire_dep],
  install: false,
)

python = import('python').find_installation('python3', required: true)

compile_fail_runner = files('../scripts/run-compile-fail.py')
ctorwire_include_dir = meson.project_source_root() / 'include'

compile_fail_flags = cpp.get_supported_arguments(['-ferror-limit=0'])

compile_fail_sources = [
  'compile_fail/abstract_unique_missing.cpp',
  'compile_fail/conflicting_shared_bindings.cpp',
  'compile_fail/conflicting_unique_factory.cpp',
  'compile_fail/dependency_cycle.cpp',
  'compile_fail/duplicate_aggregate.cpp',
  'compile_fail/duplicate_binding.cpp',
  'compile_fail/duplicate_factory_binding.cpp',
  'compile_fail/duplicate_instance_binding.cpp',
  'compile_fail/duplicate_multi_binding.cpp',
  'compile_fail/duplicate_ref_binding.cpp',
  'compile_fail/duplicate_unique_binding.cpp',
  'compile_fail/impl_not_constructible_from_deps.cpp',
  'compile_fail/impl_not_derived.cpp',
  'compile_fail/instance_factory_conflict.cpp',
  'compile_fail/instance_non_copyable.cpp',
  'compile_fail/invalid_factory_callable.cpp',
  'compile_fail/memoized_non_copyable.cpp',
  'compile_fail/missing_binding.cpp',
  'compile_fail/multi_cycle.cpp',
  'compile_fail/named_dependency_cycle.cpp',
  'compile_fail/non_virtual_destructor.cpp',
  'compile_fail/not_constructible_from_deps.cpp',
  'compile_fail/to_ref_not_derived.cpp',
]

foreach cf : compile_fail_sources
  cf_name = 'compile_fail_' + cf.split('/')[1].split('.')[0]
  test(
    cf_name,
    python,
    args: [
      compile_fail_runner,
      cpp.cmd_array(),
      '--',
      meson.current_source_dir() / cf,
      ctorwire_include_dir,
      compile_fail_flags,
    ],
  )
endforeach
