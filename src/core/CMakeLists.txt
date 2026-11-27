# SPDX-License-Identifier: GPL-3.0-only
# NoAdIME M2 词典引擎：可在无窗口、无 TSF 的进程中独立工作（D1）。

set(NA_CORE_SOURCES
    dict/DictCompiler.cpp
    dict/DictFile.cpp
    dict/DictSnapshot.cpp
    dict/DictValidator.cpp
    engine/EngineHost.cpp
    engine/FileWatcher.cpp
    phrase/PhraseStore.cpp
    pinyin/SchemeCompiler.cpp
    pinyin/SchemeTables.cpp
    pinyin/Segmenter.cpp
    pinyin/ShuangpinDecoder.cpp
    pinyin/VariantGen.cpp
    query/Candidate.cpp
    query/QueryService.cpp
    user/UserFreqStore.cpp)

add_library(noadime-core STATIC ${NA_CORE_SOURCES})

target_include_directories(noadime-core PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(noadime-core PUBLIC noadime-common)

add_library(noadime::core ALIAS noadime-core)
