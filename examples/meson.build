example_sources = [
  'basic.cpp',
  'interface_binding.cpp',
  'factory.cpp',
]

foreach src : example_sources
  name = 'example_' + src.split('.')[0]
  exe = executable(
    name,
    src,
    dependencies: [ctorwire_dep],
  )
  if get_option('build_tests')
    test(name, exe)
  endif
endforeach
