# quartz-wm can link against libXplugin directly (the default, see the
# xplugin-dock-support option) or against this prebuilt dock-support library,
# which is shipped as a binary blob.  When the latter is selected we stage the
# dylib under its runtime name, stamp its install_name, and expose it for both
# linking and installation.

libdir = get_option('prefix') / get_option('libdir')

dist_lib = 'libquartz-wm-ds.apsl.dylib'
library_basename = 'libquartz-wm-ds.1.dylib'
library_symlink = 'libquartz-wm-ds.dylib'

install_name_tool = find_program('install_name_tool')

quartz_wm_ds = custom_target(
    library_basename,
    input: dist_lib,
    output: library_basename,
    command: [
        find_program('sh'), '-c',
        'cp "$1" "$2" && "$3" -id "$4" "$2"',
        'sh',
        '@INPUT@',
        '@OUTPUT@',
        install_name_tool.full_path(),
        libdir / library_basename,
    ],
    install: true,
    install_dir: libdir,
)

install_symlink(
    library_symlink,
    pointing_to: library_basename,
    install_dir: libdir,
)

quartz_wm_ds_dep = declare_dependency(
    link_args: [quartz_wm_ds.full_path()],
    sources: [quartz_wm_ds],
)
