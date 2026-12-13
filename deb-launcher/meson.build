launcher_moc = qt6.compile_moc(
  headers: ['flatpakrunner.h', 'launcherwindow.h'],
  dependencies: qt6_widgets_dep,
)

launcher_res = qt6.compile_resources(
  name: 'netzac_launcher_resources',
  sources: 'launcher.qrc',
)

launcher_cpp_args = [
  '-DZACOS9_TEXTDOMAIN="' + textdomain + '"',
  '-DZACOS9_LOCALEDIR_DEFAULT="' + localedir + '"',
]
launcher_link_args = []

if host_machine.system() == 'windows'
  launcher_cpp_args += ['/utf-8', '/permissive-', '/Zc:__cplusplus']
  launcher_link_args += ['/ENTRY:mainCRTStartup']
endif

launcher_deps = [qt6_widgets_dep]
if host_machine.system() != 'windows'
  cpp = meson.get_compiler('cpp')
  util_dep = cpp.find_library('util', required: false)
  if util_dep.found()
    launcher_deps += [util_dep]
  endif
endif

launcher_sources = [
  'main.cpp',
  'flatpakrunner.cpp',
  'launcherwindow.cpp',
  '../shell/netzac/zacos9theme.cpp',
  launcher_moc,
  launcher_res,
]

executable('netzac-launcher',
  launcher_sources,
  include_directories: [root_inc, include_directories('../shell/netzac')],
  dependencies: launcher_deps,
  cpp_args: launcher_cpp_args,
  link_args: launcher_link_args,
  win_subsystem: 'windows',
  install: true,
  install_tag: 'netzac-deb',
)

if host_machine.system() != 'windows'
  install_symlink('netzac',
    pointing_to: 'netzac-launcher',
    install_dir: get_option('bindir'),
    install_tag: 'netzac-deb')

  install_symlink('zacos9-netzac',
    pointing_to: 'netzac-launcher',
    install_dir: get_option('bindir'),
    install_tag: 'netzac-deb')

  install_data('netzac-flatpak-setup-system',
    install_dir: get_option('libexecdir'),
    install_mode: 'rwxr-xr-x',
    install_tag: 'netzac-deb')

  install_data('br.com.g3pix.netzac.desktop',
    install_dir: get_option('datadir') / 'applications',
    install_tag: 'netzac-deb')

  install_data('../share/icons/hicolor/scalable/apps/netzac.svg',
    rename: 'br.com.g3pix.netzac.svg',
    install_dir: get_option('datadir') / 'icons' / 'hicolor' / 'scalable' / 'apps',
    install_tag: 'netzac-deb')

  deb_version_file = configure_file(
    input: 'deb-version.in',
    output: 'deb-version',
    configuration: {
      'NETZAC_VERSION': app_version,
    },
  )

  install_data(deb_version_file,
    install_dir: get_option('datadir') / 'netzac',
    install_tag: 'netzac-deb')
endif
