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

names_test = executable(
    'names-test',
    ['names-test.c', '../src/names.c'],
    include_directories: include_directories('../src'),
)
test('names', names_test)

attention_test = executable(
    'attention-test',
    ['attention-test.c', '../src/attention.c'],
    include_directories: include_directories('../src'),
)
test('attention', attention_test)

usertime_test = executable(
    'usertime-test',
    ['usertime-test.c', '../src/usertime.c'],
    include_directories: include_directories('../src'),
)
test('usertime', usertime_test)

layer_test = executable(
    'layer-test',
    ['layer-test.c', '../src/layer.c'],
    include_directories: include_directories('../src'),
    dependencies: [dependency('applewmproto'), xproto_dep],
)
test('layer', layer_test)

syncreq_test = executable(
    'syncreq-test',
    ['syncreq-test.c', '../src/syncreq.c'],
    include_directories: include_directories('../src'),
)
test('syncreq', syncreq_test)

winmenu_test = executable(
    'winmenu-test',
    ['winmenu-test.c', '../src/winmenu.c'],
    include_directories: include_directories('../src'),
)
test('winmenu', winmenu_test)
