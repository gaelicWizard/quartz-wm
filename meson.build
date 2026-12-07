project(
    'quartz-wm',
    ['c', 'objc'],
    default_options: [
        'warning_level=2',
        'c_std=gnu99',
    ],
    version: '1.3.2',
    license: 'APSL-2.0',
    meson_version: '>= 1.1.0',
)

cc = meson.get_compiler('c')

# Replacement for XORG_DEFAULT_OPTIONS
foreach flag: ['-fno-strict-aliasing']
    if cc.has_argument(flag)
        add_project_arguments(flag, language: ['c', 'objc'])
    endif
endforeach

bundle_id_prefix = get_option('bundle-id-prefix')
xplugin_dock_support = get_option('xplugin-dock-support')

version_parts = meson.project_version().split('.')

# Checks for pkg-config packages
xproto_dep = dependency('xproto', version: '>= 7.0.17')
quartzwm_deps = [
    dependency('applewm', version: '>= 1.5.0'),
    dependency('pixman-1'),
    dependency('x11'),
    dependency('xext'),
    dependency('xinerama'),
    dependency('xrandr'),
    xproto_dep,
    # XResQueryClientIds, for the PID of a client connection, is new in libXRes 1.2.
    dependency('xres', version: '>= 1.2.0'),
]

# AppKit is needed for the Cocoa run loop and NSUserDefaults integration.
quartzwm_deps += dependency('AppKit', method: 'extraframework')

# Generate config.h
conf = configuration_data()
conf.set_quoted('PACKAGE', meson.project_name())
conf.set_quoted('PACKAGE_NAME', meson.project_name())
conf.set_quoted('PACKAGE_TARNAME', meson.project_name())
conf.set_quoted('PACKAGE_VERSION', meson.project_version())
conf.set_quoted('VERSION', meson.project_version())
conf.set_quoted('PACKAGE_STRING', '@0@ @1@'.format(meson.project_name(), meson.project_version()))
conf.set_quoted('PACKAGE_BUGREPORT', 'http://xquartz.macosforge.org')
conf.set_quoted('PACKAGE_URL', '')
conf.set('PACKAGE_VERSION_MAJOR', version_parts[0])
conf.set('PACKAGE_VERSION_MINOR', version_parts[1])
conf.set('PACKAGE_VERSION_PATCHLEVEL', version_parts.length() > 2 ? version_parts[2] : '0')
conf.set_quoted('BUNDLE_ID_PREFIX', bundle_id_prefix)

if xplugin_dock_support
    conf.set('XPLUGIN_DOCK_SUPPORT', 1,
             description: 'Use libXplugin directly for dock support')
endif

foreach header: ['inttypes.h', 'stdint.h', 'stdio.h', 'stdlib.h', 'strings.h',
                 'string.h', 'sys/stat.h', 'sys/types.h', 'unistd.h']
    if cc.has_header(header)
        conf.set('HAVE_@0@'.format(header.underscorify().to_upper()), 1)
    endif
endforeach

config_h = configure_file(output: 'config.h', configuration: conf)
add_project_arguments('-DHAVE_CONFIG_H', language: ['c', 'objc'])

# include_directories('.') covers both the source root and the build root, so
# the generated config.h in the build root is reachable.
config_include = include_directories('.')

# The dock support handler can either call into libXplugin directly, or link
# against the prebuilt libquartz-wm-ds dylib.  quartz_wm_ds_dep is populated by
# lib/meson.build in the latter case.
quartz_wm_ds_dep = []
if xplugin_dock_support
    quartzwm_deps += cc.find_library('Xplugin')
else
    subdir('lib')
endif

subdir('src')
subdir('man')
subdir('tests')
