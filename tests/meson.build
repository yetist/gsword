# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com>

tests = []
python3 = find_program('python3')
xvfb_run = find_program('xvfb-run', required: false)

reference_chooser_sources = files(
  '../src/gsword-reference-chooser.c',
  '../src/gsword-reference-parser.c',
  '../src/gsword-ui.c',
)

if gtk4_dep.found()
  executable('gsword-reference-chooser-demo',
    ['reference-chooser-demo.c'] + reference_chooser_sources,
    include_directories: include_directories('../src'),
    dependencies: [gsword_dep, gtk4_dep],
    install: false,
  )
endif

if get_option('tests')
  test_config = executable('test-config', 'test-config.c',
    dependencies: [gsword_dep, glib_dep])
  test('config', test_config)
  test_markdown = executable('test-markdown',
    ['test-markdown.c', '../src/markdown.c',
     '../src/gsword-html-parser.c', '../src/gsword-html-sanitizer.c'],
    include_directories: include_directories('../src'),
    dependencies: [glib_dep, cmark_dep])
  test('markdown', test_markdown)

  test_version = executable('test-version', 'test-version.c',
    dependencies: [gsword_dep, glib_dep])
  test('version', test_version)

  test_utils = executable('test-utils', 'test-utils.c',
    dependencies: [gsword_dep, glib_dep])
  test('utils', test_utils)

  test_html = executable('test-html',
    ['test-html.c', '../src/gsword-html-parser.c',
     '../src/gsword-html-sanitizer.c',
     '../src/gsword-html-document.c', '../src/gsword-html-markup.c'],
    include_directories: include_directories('../src'),
    dependencies: [glib_dep])
  test('html', test_html)

  test_link = executable('test-link',
    ['test-link.c', '../src/gsword-link.c'],
    include_directories: include_directories('../src'),
    dependencies: [glib_dep])
  test('link', test_link)

  test_strong = executable('test-strong',
    ['test-strong.c', '../src/gsword-strong.c'],
    include_directories: include_directories('../src'),
    dependencies: [glib_dep])
  test('strong', test_strong)

  test_commentary = executable('test-commentary',
    ['test-commentary.c', '../src/gsword-commentary.c',
     '../src/gsword-html-parser.c'],
    include_directories: include_directories('../src'),
    dependencies: [glib_dep])
  test('commentary', test_commentary)

  test_webkit_path = executable('test-webkit-path',
    ['test-webkit-path.c', '../src/gsword-webkit-path.c'],
    include_directories: include_directories('../src'),
    dependencies: [glib_dep])
  test('webkit-path', test_webkit_path)

  test_manager = executable('test-manager', 'test-manager.c',
    dependencies: [gsword_dep, glib_dep])
  test('manager', test_manager)

  test_app_paths = executable('test-app-paths',
    ['test-app-paths.c', '../src/app-paths.c'],
    include_directories: include_directories('../src'),
    dependencies: [gsword_dep, glib_dep])
  test('app-paths', test_app_paths)

  test_install_source = executable('test-install-source', 'test-install-source.c',
    dependencies: [gsword_dep, glib_dep])
  test('install-source', test_install_source)

  test_local_install = executable('test-local-install', 'test-local-install.c',
    dependencies: [gsword_dep, glib_dep])
  test('local-install', test_local_install)

  test_tar = executable('test-tar', 'test-tar.c',
    dependencies: [gsword_dep, glib_dep, zlib_dep])
  test('tar', test_tar)

  test_verse_key = executable('test-verse-key', 'test-verse-key.c',
    dependencies: [gsword_dep, glib_dep])
  test('verse-key', test_verse_key)

  test_verse_list = executable('test-verse-list', 'test-verse-list.c',
    dependencies: [gsword_dep, glib_dep])
  test('verse-list', test_verse_list)

  test_reader = executable('test-reader',
    ['test-reader.c', '../src/reader-html.c',
     '../src/gsword-html-document.c', '../src/gsword-html-parser.c',
     '../src/gsword-html-sanitizer.c', '../src/gsword-crossref.c',
     '../src/gsword-reference-parser.c'],
    include_directories: include_directories('../src'),
    dependencies: [gsword_dep, glib_dep, zlib_dep],
    c_args: ['-DGSW_TEST_LOCALE_DIR="' + meson.project_source_root() + '/data/locales.d"'])
  test('reader', test_reader)

  test_genbook_write = executable('test-genbook-write', 'test-genbook-write.c',
    dependencies: [gsword_dep, glib_dep])
  test('genbook-write', test_genbook_write)

  test_cache = executable('test-cache', 'test-cache.c',
    dependencies: [gsword_dep, glib_dep])
  test('cache', test_cache)

  test_concurrent = executable('test-concurrent', 'test-concurrent.c',
    dependencies: [gsword_dep, glib_dep])
  test('concurrent', test_concurrent)

  test_prayer_store = executable('test-prayer-store',
    ['test-prayer-store.c', '../src/prayer-store.c', '../src/app-db.c', '../src/app-schema.c',
     '../src/app-paths.c'],
    include_directories: include_directories('../src'),
    dependencies: [gsword_dep, glib_dep, dependency('sqlite3')])
  test('prayer-store', test_prayer_store)

  test_app_db = executable('test-app-db',
    ['test-app-db.c', '../src/app-db.c', '../src/app-schema.c', '../src/app-paths.c'],
    include_directories: include_directories('../src'),
    dependencies: [gsword_dep, glib_dep, dependency('sqlite3')])
  test('app-db', test_app_db)

  test_insight_store = executable('test-insight-store',
    ['test-insight-store.c', '../src/insight-store.c', '../src/app-db.c', '../src/app-schema.c',
     '../src/app-paths.c'],
    include_directories: include_directories('../src'),
    dependencies: [gsword_dep, glib_dep, dependency('sqlite3')])
  test('insight-store', test_insight_store)

  test_verse_lists = executable('test-verse-lists',
    ['test-verse-lists.c', '../src/notes-store.c', '../src/app-db.c', '../src/app-schema.c',
     '../src/app-paths.c'],
    include_directories: include_directories('../src'),
    dependencies: [gsword_dep, glib_dep, dependency('sqlite3')])
  test('verse-lists', test_verse_lists)

  test_bookmark_store = executable('test-bookmark-store',
    ['test-bookmark-store.c', '../src/bookmark-store.c', '../src/app-db.c', '../src/app-schema.c',
     '../src/app-paths.c'],
    include_directories: include_directories('../src'),
    dependencies: [gsword_dep, glib_dep, dependency('sqlite3')])
  test('bookmark-store', test_bookmark_store)

  test_app_schema = executable('test-app-schema',
    ['test-app-schema.c', '../src/app-db.c', '../src/app-schema.c',
     '../src/app-paths.c'],
    include_directories: include_directories('../src'),
    dependencies: [gsword_dep, glib_dep, dependency('sqlite3')])
  test('app-schema', test_app_schema)

  test_codec = executable('test-codec', 'test-codec.c',
    dependencies: [gsword_dep, glib_dep, zlib_dep],
    c_args: extra_c_args)
  test('codec', test_codec)

  test_status = executable('test-status', 'test-status.c',
    dependencies: [gsword_dep, glib_dep])
  test('status', test_status)

  test_async = executable('test-async', 'test-async.c',
    dependencies: [gsword_dep, glib_dep])
  test('async', test_async)

  test_cipher = executable('test-cipher', 'test-cipher.c',
    dependencies: [gsword_dep, glib_dep])
  test('cipher', test_cipher)

  test_render = executable('test-render', 'test-render.c',
    dependencies: [gsword_dep, glib_dep])
  test('render', test_render)

  test_image_utils = executable('test-image-utils',
    ['test-image-utils.c', '../src/image-utils.c'],
    include_directories: include_directories('../src'),
    dependencies: [glib_dep])
  test('image-utils', test_image_utils)

  test_locale = executable('test-locale', 'test-locale.c',
    dependencies: [gsword_dep, glib_dep],
    c_args: ['-DGSW_TEST_LOCALE_DIR="' + meson.project_source_root() + '/data/locales.d"'])
  test('locale', test_locale)

  test_encoding = executable('test-encoding', 'test-encoding.c',
    dependencies: [gsword_dep, glib_dep])
  test('encoding', test_encoding)

  test_search = executable('test-search', 'test-search.c',
    dependencies: [gsword_dep, glib_dep])
  test('search', test_search)

  test('locales', python3,
    args: [files('../tools/validate-locales.py')],
    timeout: 60)

  desktop_file_validate = find_program('desktop-file-validate', required: false)
  if desktop_file_validate.found()
    test('desktop-file', desktop_file_validate,
      args: [meson.project_source_root() / 'data/org.gsword.GSword.desktop'])
  endif

  appstreamcli = find_program('appstreamcli', required: false)
  if appstreamcli.found()
    test('appstream', appstreamcli,
      args: ['validate', '--no-net',
             meson.project_source_root() / 'data/org.gsword.GSword.metainfo.xml'])
  endif

  if get_option('introspection')
    test('introspection', python3,
      args: [files('test-introspection.py')],
      env: [
        'GI_TYPELIB_PATH=' + meson.project_build_root(),
        'LD_LIBRARY_PATH=' + meson.project_build_root(),
      ],
      depends: gir,
      timeout: 60)
  endif

  test_install_http = executable('test-install-http', 'test-install-http.c',
    dependencies: [gsword_dep, glib_dep])
  test_install_http_async = executable('test-install-http-async',
    'test-install-http-async.c',
    dependencies: [gsword_dep, glib_dep])
  test('install-http', python3,
    args: [files('run-http-install-test.py'), test_install_http,
           test_install_http_async],
    timeout: 120)

  if gtk4_dep.found()
    content_view_sources = files(
      '../src/gsword-content-view.c',
      '../src/gsword-html-document.c',
      '../src/gsword-html-parser.c',
      '../src/gsword-html-sanitizer.c',
      '../src/gsword-webkit-path.c',
    )
    content_view_deps = [gsword_dep, gtk4_dep]
    content_view_sources += files('../src/gsword-webkit-context.c')
    content_view_deps += webkit_dep

    test_content_view = executable('test-content-view',
      ['test-content-view.c'] + content_view_sources,
      include_directories: include_directories('../src'),
      dependencies: content_view_deps,
    )
    if xvfb_run.found() and get_option('b_sanitize') == 'none'
      test('content-view', xvfb_run,
        args: ['-a', test_content_view],
        env: [
          'GSETTINGS_BACKEND=memory',
          'ASAN_OPTIONS=detect_leaks=0',
          'GDK_BACKEND=x11',
          'GSK_RENDERER=cairo',
          'WEBKIT_DISABLE_COMPOSITING_MODE=1',
          # GitHub Actions runners cannot create the loopback interface
          # inside WebKit's bubblewrap sandbox.
          'WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1',
          'NO_AT_BRIDGE=1',
          'GTK_A11Y=none',
        ],
        is_parallel: false,
        timeout: 60)
    endif

    test_reference_chooser = executable('test-reference-chooser',
      ['test-reference-chooser.c'] + reference_chooser_sources,
      include_directories: include_directories('../src'),
      dependencies: [gsword_dep, gtk4_dep],
      c_args: [
        '-DGSW_TEST_LOCALE_DIR="' +
        meson.project_source_root() + '/data/locales.d"',
      ],
    )
    test('reference-chooser', test_reference_chooser, timeout: 30)

    if xvfb_run.found()
      test_ui_smoke = executable('test-ui-smoke',
        ['test-ui-smoke.c'] + reference_chooser_sources,
        include_directories: include_directories('../src'),
        dependencies: [gsword_dep, gtk4_dep],
        c_args: [
          '-DGSW_TEST_LOCALE_DIR="' +
          meson.project_source_root() + '/data/locales.d"',
        ],
      )
      test('ui-smoke', xvfb_run,
        args: ['-a', test_ui_smoke],
        env: ['GSETTINGS_BACKEND=memory', 'ASAN_OPTIONS=detect_leaks=0', 'GTK_A11Y=none'],
        is_parallel: false,
        timeout: 30)
    endif
  endif
endif
