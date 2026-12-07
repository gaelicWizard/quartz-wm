quartz_wm_sources = [
    'attention.c',
    'client-process.m',
    'decor.c',
    'dock-support-handler.m',
    'force-quit.m',
    'frame.m',
    'hung.c',
    'icon.c',
    'main.m',
    'moveresize.c',
    'utils.m',
    'x-input.m',
    'x-list.c',
    'x-screen.m',
    'x-window.m',
    'x11-geometry.c',
]

executable(
    'quartz-wm',
    quartz_wm_sources,
    config_h,
    include_directories: [config_include, include_directories('../lib')],
    c_args: ['-DXP_NO_X_HEADERS'],
    objc_args: ['-DXP_NO_X_HEADERS'],
    dependencies: quartzwm_deps + quartz_wm_ds_dep,
    install: true,
)
