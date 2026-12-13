project('zacos9-netzac', 'cpp',
  version: '1.0.18',
  license: 'GPL-3.0-or-later',
  meson_version: '>=1.0',
  default_options: ['cpp_std=c++17', 'warning_level=2'])

# Human-facing product metadata. On Windows these become the VERSIONINFO of the
# executable (Properties > Details), so they live here as a single source.
product_name = 'Netzac Navigator'
product_description = 'Netzac web browser'
product_company = 'G3Pix Ltda'
product_copyright = 'Copyright (C) 2026 Lucas Guimarães (@guimaraeslucas)'

app_version = get_option('app_version').strip()
if app_version.startswith('v') or app_version.startswith('V')
  app_version = app_version.substring(1)
endif
if app_version == ''
  app_version = meson.project_version()
endif

configure_file(
  input: 'netzac_version.h.in',
  output: 'netzac_version.h',
  configuration: {
    'NETZAC_VERSION': app_version,
  },
)

root_inc = include_directories('.')

textdomain = get_option('textdomain')
localedir = get_option('prefix') / get_option('localedir')

qt6 = import('qt6')
i18n = import('i18n')

if get_option('deb_launcher_only')
  qt6_widgets_dep = dependency('qt6',
    modules: ['Core', 'Gui', 'Widgets'])
  subdir('deb-launcher')
  subdir('po')
else
  qt6_dep = dependency('qt6',
    modules: ['Core', 'Gui', 'Network', 'Widgets', 'PrintSupport', 'WebChannel', 'WebEngineCore', 'WebEngineWidgets'])

  subdir('shell/netzac')
  subdir('po')

  install_data('share/applications/netzac.desktop',
    install_dir: get_option('datadir') / 'applications',
    install_tag: 'netzac')

  install_data('share/icons/hicolor/scalable/apps/netzac.svg',
    install_dir: get_option('datadir') / 'icons' / 'hicolor' / 'scalable' / 'apps',
    install_tag: 'netzac')

  if get_option('flatpak')
    install_data('share/metainfo/br.com.g3pix.netzac.metainfo.xml',
      install_dir: get_option('datadir') / 'metainfo',
      install_tag: 'netzac')
  endif
endif
