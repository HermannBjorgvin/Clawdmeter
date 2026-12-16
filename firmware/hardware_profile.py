"""PlatformIO PRE script. Bind one board to its profile before dependency discovery."""

import os

Import("env")

# A direct pio run uses its own HAL. The profile builder reuses one environment
# for its siblings. Both routes use the same PlatformIO source filters.
board = os.environ.get("CLAWD_BUILD_BOARD", env["PIOENV"])
section = "env:" + board
config = env.GetProjectConfig()
if config.get(section, "extends") != env.GetProjectOption("extends"):
    raise ValueError(f"{board} is outside {env['PIOENV']}'s hardware profile")
env.Replace(SRC_FILTER=config.get(section, "build_src_filter"))


src = env.subst("$PROJECT_SRC_DIR")
defines = config.get(section, "custom_hal_defines", "").split()


def board_options(env, node):
    path = node.srcnode().get_abspath()
    if path == os.path.join(src, "build_info.cpp"):
        flags = [("CLAWD_BOARD_ID", env.StringifyMacro(board))]
    elif defines and path.startswith(os.path.join(src, "boards", "")):
        flags = defines
    else:
        return node
    return env.Object(node, CPPDEFINES=list(env["CPPDEFINES"]) + flags)


# SCons tracks board-specific flags in the affected object signatures even
# when two boards use the same HAL folder (LCD-2.1 and LCD-2.8C).
env.AddBuildMiddleware(board_options)
