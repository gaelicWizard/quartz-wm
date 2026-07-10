custom_target(
    'quartz-wm.1',
    input: 'quartz-wm.man',
    output: 'quartz-wm.1',
    command: [
        find_program('sed'),
        '-e', 's|__bundle_id_prefix__|@0@|g'.format(bundle_id_prefix),
        '@INPUT@',
    ],
    capture: true,
    install: true,
    install_dir: get_option('mandir') / 'man1',
)
