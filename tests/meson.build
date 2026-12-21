test_engine = executable('test-engine', 'test-engine.c',
  dependencies: [llg_dep],
  install: false,
)

test_env = []
if get_option('test_data_root') != ''
  test_env += 'LLG_TEST_DATA_ROOT=' + get_option('test_data_root')
endif

test('llg-engine', test_engine,
  env: test_env,
  timeout: 600)
