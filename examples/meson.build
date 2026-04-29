example_sources = [
  'basic.cpp',
  'interface_binding.cpp',
  'factory.cpp',
]

foreach src : example_sources
  name = 'example_' + src.split('.')[0]
  executable(
    name,
    src,
    dependencies: [ctorwire_dep],
  )
endforeach
