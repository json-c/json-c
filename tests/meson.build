#This hack is needed for Windows tests
test_lib = static_library(
  'jsonctest',
  objects: libjson.extract_all_objects(
    recursive: false,
  ),
  build_by_default: false,
  install: false,
)

fs = import('fs')

test_deps = declare_dependency(
  include_directories: '..',
  link_with: test_lib,
)

# List of test sources, expected output files, and extra dependencies (if any)
test_cases = [
  ['shellcheck.test'],
  ['test1', 'test1.expected'],
  ['test2', 'test2.expected'],
  ['test4', 'test4.expected'],
  ['testReplaceExisting', 'testReplaceExisting.expected'],
  ['test_object_add_failure', 'test_object_add_failure.expected'],
  ['test_object_churn', 'test_object_churn.expected'],
  ['test_cast', 'test_cast.expected'],
  ['test_charcase', 'test_charcase.expected'],
  ['test_compare', 'test_compare.expected'],
  ['test_deep_copy', 'test_deep_copy.expected'],
  ['test_deep_nesting', 'test_deep_nesting.expected'],
  ['test_double_serializer', 'test_double_serializer.expected'],
  ['test_embedded_nul', 'test_embedded_nul.expected'],
  ['test_float', 'test_float.expected'],
  ['test_int_add', 'test_int_add.expected'],
  ['test_int_get', 'test_int_get.expected'],
  ['test_locale', 'test_locale.expected'],
  ['test_null', 'test_null.expected'],
  ['test_parse', 'test_parse.expected'],
  ['test_parse_int64', 'test_parse_int64.expected'],
  ['test_printbuf', 'test_printbuf.expected'],
  ['test_set_serializer', 'test_set_serializer.expected'],
  ['test_set_value', 'test_set_value.expected'],
  ['test_strerror', 'test_strerror.expected'],
  ['test_table_resize', 'test_table_resize.expected'],
  ['test_util_file', 'test_util_file.expected'],
  ['test_visit', 'test_visit.expected'],
  ['test_object_iterator', 'test_object_iterator.expected'],
]

# test_container_release uses json_pointer_set()
if not get_option('disable_json_pointer')
  test_cases += [['test_container_release', 'test_container_release.expected']]
endif

# test_tokener_oom and test_serialize_oom replace the C runtime allocator to
# inject allocation failures; as in the CMake build, only run them where that
# is reliable.
if host_machine.system() not in ['windows', 'darwin']
  test_cases += [
    ['test_tokener_oom', 'test_tokener_oom.expected'],
    ['test_serialize_oom', 'test_serialize_oom.expected'],
  ]
endif

cloexec_threads = dependency('threads', required: false)
if host_machine.system() != 'windows' and cloexec_threads.found()
  test_cases += [['test_util_file_cloexec', 'test_util_file_cloexec.expected', [cloexec_threads]]]
endif

if not get_option('disable_json_pointer')
  test_cases += [
    ['test_json_pointer', 'test_json_pointer.expected'],
    ['test_safe_json_pointer_set', 'test_safe_json_pointer_set.expected'],
  ]
  if not get_option('disable_json_patch')
    test_cases += [['test_json_patch', 'test_json_patch.expected']]
  endif
endif

# Copy expected files and test data
expected_files = []
foreach t : test_cases
  if t.length() > 1
    expected_files += t[1]
  endif
endforeach

foreach f : expected_files + ['valid.json', 'valid_nested.json', 'json_patch_spec_tests.json', 'json_patch_tests.json']
  configure_file(input: f, output: f, copy: true)
endforeach

# Build and register tests
special_args = {
  'test_json_patch': ['.'],
  'test_util_file': ['.'],
}

testdir = meson.current_build_dir()
message('Test data directory: ' + testdir)

foreach t : test_cases
  name = t[0]
  env_expected = []
  if t.length() > 1
    expected = t[1]
    # XXX does this do anything?
    env_expected = ['EXPECTED_FILE=' + meson.current_build_dir() / expected]
  endif
  case_deps = [test_deps]
  if t.length() > 2
    # Append any test-case specific dependencies
    case_deps += t[2]
  endif
  if fs.exists(name + '.c')
    exe = executable(name, name + '.c',
      dependencies: case_deps,
      build_by_default: false
    )
  else
    exe = find_program(name)
  endif

  test(name, exe,
    args: special_args.get(name, []),
    env: env_expected,
    workdir: testdir
  )
endforeach
