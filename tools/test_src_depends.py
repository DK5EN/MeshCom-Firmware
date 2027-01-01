# A test that includes a source file through a macro (to keep it from the library finder) hides it from the build: after a
# change to that file the old object stays and the test passes or fails on old code. This names the dependency.
#
#   custom_test_src_depends =
#       <test object below the build dir> <source file>
Import("env")  # noqa: F821

for line in env.GetProjectOption("custom_test_src_depends", "").splitlines():  # noqa: F821
    if line.strip():
        obj, src = line.split()
        env.Depends("$BUILD_DIR/" + obj, "$PROJECT_DIR/" + src)  # noqa: F821
