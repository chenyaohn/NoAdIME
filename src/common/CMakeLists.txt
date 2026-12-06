# SPDX-License-Identifier: GPL-3.0-only
# NoAdIME M1 公共基础层：只依赖 Windows SDK，不含业务逻辑。

add_library(noadime-common STATIC
    ComGuard.cpp
    ErrorCode.cpp
    FileUtil.cpp
    Log.cpp
    MappedFile.cpp
    Paths.cpp
    Settings.cpp
    Time.cpp
    Utf.cpp)

target_include_directories(noadime-common PUBLIC "${CMAKE_SOURCE_DIR}/src")

# 仅链接 Windows SDK 自带导入库（D9：运行时第三方依赖为零）
target_link_libraries(noadime-common PUBLIC
    kernel32
    user32
    advapi32
    shell32
    ole32
    uuid
    shlwapi
    version)

add_library(noadime::common ALIAS noadime-common)
