icon_test = executable(
    'icon-test',
    ['icon-test.c', '../src/icon.c'],
    include_directories: include_directories('../src'),
)
test('icon', icon_test)

moveresize_test = executable(
    'moveresize-test',
    ['moveresize-test.c', '../src/moveresize.c'],
    include_directories: include_directories('../src'),
    dependencies: xproto_dep,
)
test('moveresize', moveresize_test)

decor_test = executable(
    'decor-test',
    ['decor-test.c', '../src/decor.c'],
    include_directories: include_directories('../src'),
)
test('decor', decor_test)

hung_test = executable(
    'hung-test',
    ['hung-test.c', '../src/hung.c'],
    include_directories: include_directories('../src'),
)
test('hung', hung_test)

attention_test = executable(
    'attention-test',
    ['attention-test.c', '../src/attention.c'],
    include_directories: include_directories('../src'),
)
test('attention', attention_test)
