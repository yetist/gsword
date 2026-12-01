# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com>

adw_dep = dependency('libadwaita-1', version: '>=1.4', required: false)
sqlite3_dep = dependency('sqlite3', required: false)
gtksourceview_dep = dependency('gtksourceview-5', required: false)

if gtk4_dep.found() and adw_dep.found() and sqlite3_dep.found()
  app_deps = [gsword_dep, gtk4_dep, adw_dep, sqlite3_dep]
  icon_install_dir = join_paths(
    get_option('prefix'), get_option('datadir'), 'icons')
  app_c_args = [
    '-DGSW_ICON_DIR="' + icon_install_dir + '"',
    '-DGSW_SOURCE_ICON_DIR="' + meson.project_source_root() + '/data/icons"',
  ]
  if gtksourceview_dep.found()
    app_deps += gtksourceview_dep
    app_c_args += '-DHAVE_GTKSOURCEVIEW=1'
  endif

  app_sources = [
    'main.c', 'application.c', 'window.c', 'window-services.c', 'reader-history.c',
    'search-page.c', 'teaching-page.c', 'resource-page.c', 'image-utils.c', 'image-view.c',
    'notes-page.c', 'plan-page.c', 'devotion-page.c',
    'memory-page.c', 'library-page.c', 'module-sidebar.c',
    'study-panel.c', 'workspace-page.c', 'workspace-pane.c',
    'reader-page.c', 'reader-toolbar.c', 'preferences-dialog.c',
    'notes-store.c', 'plan-store.c', 'prayer-store.c', 'insight-store.c',
    'bookmark-store.c', 'app-db.c', 'app-schema.c', 'personal-page.c',
    'today-page.c',
    'prayer-page.c', 'insight-page.c', 'bookmark-page.c',
    'collections-page.c', 'app-paths.c', 'app-locale.c',
    'reference-utils.c', 'format-utils.c', 'gsword-ui.c', 'gsword-crossref.c', 'reference-selection.c', 'verse-preview.c',
    'gsword-page.c', 'window-help.c', 'window-pages.c', 'window-actions.c', 'window-session.c', 'reader-context-menu.c', 'reader-crossref.c', 'reader-copy.c', 'reader-range.c', 'reader-reference-sync.c', 'notes-editor.c', 'notes-list.c', 'library-module-row.c', 'library-module-details.c', 'library-source-dialog.c', 'library-install-queue.c',
    'study-original.c', 'study-lexicon.c', 'study-commentary.c', 'study-strongs.c',
    'gsword-reference-chooser.c', 'gsword-reference-parser.c',
    'gsword-html-parser.c', 'gsword-html-sanitizer.c', 'gsword-html-document.c',
    'gsword-html-markup.c', 'gsword-link.c', 'gsword-strong.c',
    'gsword-commentary.c',
    'gsword-content-view.c', 'reader-html.c', 'markdown.c',
    'window-links.c',
  ]

  app_deps += webkit_dep
  app_deps += cmark_dep
  app_sources += ['gsword-webkit-context.c', 'gsword-webkit-path.c']

  gsword_app = executable('gsword', app_sources,
    dependencies: app_deps,
    c_args: app_c_args,
    install: true,
  )

  if get_option('tests')
    xvfb_run = find_program('xvfb-run', required: false)
    if xvfb_run.found() and get_option('b_sanitize') == 'none'
      sh = find_program('sh')
      test('app-ui-smoke', xvfb_run,
        args: [
          '-a', sh.full_path(),
          meson.project_source_root() / 'tests/app-ui-smoke.sh',
          gsword_app.full_path(),
        ],
        is_parallel: false,
        timeout: 30)
    endif
  endif

  install_data(
    'org.gsword.GSword.gschema.xml',
    install_dir: get_option('datadir') / 'glib-2.0' / 'schemas',
  )

  gnome.compile_schemas(
    depend_files: files('org.gsword.GSword.gschema.xml'),
  )
endif
