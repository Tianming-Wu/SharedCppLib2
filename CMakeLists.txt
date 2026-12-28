cmake_minimum_required(VERSION 3.20)

# if(POLICY CMP0111)
#     cmake_policy(SET CMP0111 NEW)
# endif()

project(SharedCppLib2
    VERSION 3.9.1
    LANGUAGES CXX
)

# 基本配置
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 编译选项

# 安装路径配置  
include(GNUInstallDirs)

# 同一套源码编两次：普通库，与 SCL2EventSubsystem 用的变体（开 SCL2_EVENT_SUBSYSTEM 宏）。
# 变体的库文件、导出集、包名都另放一套，普通库的安装不受影响；两者不可混链，
# 见 include/scl2mode.hpp 里的护栏。
option(SCL2_EVENT_SUBSYSTEM "Build the variant used by SCL2EventSubsystem" OFF)

if(SCL2_EVENT_SUBSYSTEM)
    set(INSTALL_LIBDIR ${CMAKE_INSTALL_LIBDIR}/event)
    set(SCL2_EXPORT_SET scl2eventScl2Targets)
    set(SCL2_EXPORT_FILE scl2eventScl2Targets.cmake)
    set(SCL2_EXPORT_NAMESPACE scl2event::)
    set(SCL2_EXPORT_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/scl2event)
else()
    set(INSTALL_LIBDIR ${CMAKE_INSTALL_LIBDIR}/scl2)
    set(SCL2_EXPORT_SET SharedCppLib2Targets)
    set(SCL2_EXPORT_FILE SharedCppLib2Targets.cmake)
    set(SCL2_EXPORT_NAMESPACE SharedCppLib2::)
    set(SCL2_EXPORT_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SharedCppLib2)
endif()

set(INSTALL_INCLUDEDIR ${CMAKE_INSTALL_INCLUDEDIR}/SharedCppLib2)

# 防止编码报错
add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/source-charset:utf-8>")

# 添加类型后缀
set(CMAKE_DEBUG_POSTFIX "d")
set(CMAKE_RELEASE_POSTFIX "")
set(CMAKE_RELWITHDEBINFO_POSTFIX "rd")
set(CMAKE_MINSIZEREL_POSTFIX "s")

# 头文件目录
include_directories("include" "${CMAKE_CURRENT_BINARY_DIR}/include/SharedCppLib2/")

# 生成版本信息头文件
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/include/SharedCppLib2")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/version.hpp.in"
    "${CMAKE_CURRENT_BINARY_DIR}/include/SharedCppLib2/version.hpp"
)

# 构建输出目录
# set(LIBRARY_OUTPUT_PATH ${PROJECT_BINARY_DIR}/lib)

# API 定义文件
add_library(api INTERFACE include/api.hpp)

# Header-only modules (INTERFACE targets)
set(INTERFACE_TARGET_LIST
    hmac compression logh rerr bits cache exexception engineering multindex percentage RAII singleinst
    structural_binding typemask orderedmap undostack rational
    network base64 unixsocket
)

add_library(rational INTERFACE include/rational.hpp)
add_library(hmac INTERFACE include/hmac.hpp)
add_library(compression INTERFACE include/compression.hpp)
add_library(logh INTERFACE include/logh.hpp)
add_library(rerr INTERFACE include/rerr.hpp)
add_library(bits INTERFACE include/bits.hpp)
add_library(cache INTERFACE include/cache.hpp)
add_library(exexception INTERFACE include/exexception.hpp)
add_library(engineering INTERFACE include/engineering.hpp)
add_library(multindex INTERFACE include/multindex.hpp)
add_library(percentage INTERFACE include/percentage.hpp)
add_library(RAII INTERFACE include/RAII.hpp)
add_library(singleinst INTERFACE include/singleinst.hpp)
add_library(structural_binding INTERFACE include/structural_binding.hpp)
add_library(typemask INTERFACE include/typemask.hpp)
# orderedmap 是 header-only 的模板容器（有序 map），标准库自包含，不依赖其他模块。
add_library(orderedmap INTERFACE include/orderedmap.hpp)
# undostack 是 header-only 的撤销/重做栈（快照式 undostack + 命令式 commandstack），
# 只依赖标准库，所以是 INTERFACE 目标，没有对应的源文件。
add_library(undostack INTERFACE include/undostack.hpp)
# unixsocket 是 POSIX 专有的头文件模块（AF_UNIX）；在 Windows 上它什么都不定义，只是发一条
# 警告，所以做成 INTERFACE 目标，不需要（也不能有）对应的源文件。
add_library(unixsocket INTERFACE include/unixsocket.hpp)
target_link_libraries(unixsocket INTERFACE basic)

# 定义所有库
add_library(basic STATIC
    src/bytearray.cpp src/ansiio.cpp src/color.cpp src/stringlist.cpp
    src/stringlist_regex.cpp src/basics.cpp src/string.cpp src/xstring.cpp
    src/variant.cpp src/stream.cpp
)
# Propagate generated header dir for add_subdirectory consumers
target_include_directories(basic PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include/SharedCppLib2>"
)

add_library(sha256 STATIC src/sha256.cpp)
add_library(sha512 STATIC src/sha512.cpp)
add_library(sha1 STATIC src/sha1.cpp)
add_library(crc32 STATIC src/crc32.cpp)
add_library(zlib STATIC src/zlib.cpp)
add_library(indexer STATIC src/indexer.cpp)
add_library(regexfilter STATIC src/regexfilter.cpp)
add_library(logt STATIC src/logt.cpp)
add_library(logc STATIC src/logc.cpp)
add_library(base64 INTERFACE)
target_link_libraries(base64 INTERFACE basic)
add_library(platform STATIC src/platform.cpp)
# perm 只链接 basic（stringlist / str_to_wstr）；
# platform 对它是**头依赖**（只用 OS_* 宏与 fs 别名，不调用 platform 的函数，故不 link）。
# Windows 下另需 Advapi32（SID / token）与 Shell32（ShellExecuteEx）。
add_library(perm STATIC src/perm.cpp)
# process 两个平台都有实现（Windows 走匿名管道 + WaitForMultipleObjects，Unix 走 pipe/fork
# + poll），头文件本身平台无关：native handle 以 std::intptr_t 传递，不引入 windows.h。
# 它用 platform::windows::TranslateErrorW 把 Win32 错误码转成文本，故私有链接 platform。
add_library(process STATIC src/process.cpp)
target_link_libraries(process PUBLIC basic PRIVATE platform)
add_library(arguments STATIC src/arguments.cpp)
add_library(ini STATIC src/ini.cpp)
add_library(xml STATIC src/xml.cpp)
# xml2 是保真 XML 模块，标准库自包含（不依赖 basic）
add_library(xml2 STATIC src/xml2.cpp)
# json2 是保真 JSON 模块（保序 + 原文保留），同样是标准库自包含（不依赖 basic）
add_library(json2 STATIC src/json2.cpp)
# encoding 是编码边界上的辅助函数（路径、代码页），标准库自包含（不依赖 basic）；
# Windows 上它调用系统的转换 API，其他平台上这些转换返回原字符串。
add_library(encoding STATIC src/encoding.cpp)
add_library(abstract STATIC src/abstract.cpp)
add_library(debug STATIC src/debug.cpp)
add_library(console STATIC src/console.cpp)
add_library(aes STATIC src/aes.cpp)
add_library(keydb STATIC src/keydb.cpp)
add_library(types STATIC src/scltypes.cpp)
add_library(condition STATIC src/condition.cpp src/condition_parser.cpp)
add_library(filesystem STATIC src/filesystem.cpp)
add_library(datauri STATIC src/datauri.cpp)
add_library(json STATIC src/json.cpp)
add_library(toml STATIC src/toml.cpp)
# toml 的表是有序 map：orderedmap 是 header-only 的独立模块，所以这里公开依赖它
# （include/orderedmap.hpp 出现在 toml.hpp 里，消费方需要它的 include 目录）。
# basic 那一条是 foreach 顺手带上的，toml 自身并不调用 basic。
target_link_libraries(toml PUBLIC orderedmap)
# settings 是一个设置对象，底下是 json2 / toml / ini / xkeydb 四种存储，所以这四条都是公开依赖。
add_library(settings STATIC src/settings.cpp)
target_link_libraries(settings PUBLIC json2 toml ini xkeydb)
add_library(i18n STATIC src/i18n.cpp)
add_library(yaml STATIC src/yaml.cpp)
add_library(bitmap STATIC src/bitmap.cpp)
add_library(qrcode STATIC src/qrcode.cpp)
# barcode 只产出 1-bit 矩阵，和其它码制模块一样画在 bitmap 上
add_library(barcode STATIC src/barcode.cpp)
# png 依赖 bitmap（像素容器）、zlib（IDAT 就是 zlib 流）、crc32（块校验）
add_library(png STATIC src/png.cpp)

# xkeydb 是 keydb 的另一个实现：值用 variant，尺寸用固定 64 位，文件可加密 / 压缩 / 校验
add_library(xkeydb STATIC src/xkeydb.cpp)

add_library(fileio STATIC src/fileio.cpp)
add_library(file STATIC src/file.cpp)
# resourced 是资源查找模块：容器 ResourcePack 的目录是有序 map，orderedmap 是 header-only 的独立模块，
# 所以这里公开依赖它。Windows 上还有“字节变成平台对象”的一部分（图标 / 光标），要 user32 与 gdi32。
add_library(resourced STATIC src/resourced.cpp)
target_link_libraries(resourced PUBLIC orderedmap singleinst)
if(WIN32)
    target_link_libraries(resourced PRIVATE user32 gdi32)
endif()

# resgen 是**构建期**的生成器：把资源目录打成一个容器。它不属于 resourced ——
# 编译期要知道的和加载期要知道的不是一回事（就像 SFX 不带压缩，它只需要会解压）。
# 但两边共享格式：resgen 链接 resourced 并直接调 ResourcePack::dump()，
# 所以容器布局只有一份实现，写端与读端不可能各自漂移。
# 它不随包分发二进制，而是把源码装出去，由消费方在它自己的构建里编出来
# （见 cmake/resources.cmake 与 tools/resgen.cpp 里的说明）。
# 同时也装一份可执行文件到 bin/：交叉编译或 CI 想把它拿到目标平台上跑时得够得着它。
add_executable(resgen tools/resgen.cpp)
target_link_libraries(resgen PRIVATE resourced)
install(TARGETS resgen RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

add_library(uri STATIC src/uri.cpp)

# pipe 是 Windows 命名管道的封装；POSIX 上它什么都不定义，只发一条提示，
# 所以源文件在那边编成空对象（静态库在两边都存在，方便写可移植代码）。
add_library(pipe STATIC src/pipe.cpp)
target_link_libraries(pipe PUBLIC basic)
target_link_libraries(pipe PRIVATE platform)

# serial 是串口：Windows 走 COMM API，POSIX 走 termios。头文件和 process 一样不引入平台头
# （句柄以 std::intptr_t 传递），平台差异全在 serial.cpp。Windows 上的端口枚举读注册表，
# 所以还要 advapi32。
add_library(serial STATIC src/serial.cpp)
target_link_libraries(serial PUBLIC basic PRIVATE platform)
if(WIN32)
    target_link_libraries(serial PRIVATE advapi32)
endif()

add_library(network_core STATIC src/network.cpp)
add_library(network_dns STATIC src/dns.cpp)
add_library(network_tcp STATIC src/tcpclient.cpp src/tcpserver.cpp)
add_library(network_udp STATIC src/udp.cpp)

# 地址类型与解析：dns 只依赖 core（core 不反向依赖 dns，将来换解析实现只动这里）
target_link_libraries(network_dns PUBLIC basic network_core)
target_link_libraries(network_udp PUBLIC basic network_core network_dns)

add_library(network_http STATIC
    src/http.cpp
    src/httpserver.cpp
    src/httpclient.cpp
)
# httpclient/httpserver 基于 tcp::client/server（network_tcp）与 transport_interface
# （basic）；依赖声明为 PUBLIC，find_package 消费方才能自动带上这些库
target_link_libraries(network_http PUBLIC basic network_core network_tcp)

add_library(network_io STATIC src/network_io.cpp)
target_link_libraries(network_io PUBLIC network_http network_tcp uri fileio basic)

# WebSocket 协议层：只依赖 transport_interface（basic）与握手用的 sha1；
# 因此同一份实现既能跑在 tcp::client 上，也能跑在 SCL2Ext 的 TLS transport 上。
add_library(network_ws STATIC src/wsclient.cpp)
target_link_libraries(network_ws PUBLIC basic PRIVATE sha1 network_tcp)

# Aggregate target — link this to get all network functionality
add_library(network INTERFACE)
target_link_libraries(network INTERFACE
    network_core network_dns network_tcp network_udp network_http network_io network_ws
)

# 禁用 MSVC 的显式模板实例化警告
if(MSVC)
    target_compile_options(arguments PRIVATE /wd4661)
endif()

# 库依赖关系
target_link_libraries(logc PUBLIC logt)
target_link_libraries(hmac INTERFACE api basic)
# compression 的内容均为 header-only（provider 的类型擦除层），只依赖 basic
target_link_libraries(compression INTERFACE api basic)

# 平台依赖
target_link_libraries(arguments PUBLIC platform) # wstring 转换等功能需要平台相关支持
# target_link_libraries(debug PUBLIC platform) # 需要用户自行链接以使用 platform 提供的功能

# datauri 依赖
target_link_libraries(datauri PUBLIC basic)

# network_tcp uses basic for the virtual stream interface (basic_istream/basic_ostream)
# and depends on network_core/dns for addresses and name resolution
target_link_libraries(network_tcp PUBLIC basic network_core network_dns)

# basic 库依赖关系
foreach(target
    regexfilter logc sha256 sha512 sha1 crc32 arguments ini abstract
    xml keydb perm condition datauri json toml i18n yaml aes settings
    fileio file resourced uri zlib
    bitmap qrcode barcode png xkeydb
)
    target_link_libraries(${target} PUBLIC basic)
endforeach()

# qrcode 依赖 bitmap（调用 bitmap<bool> 的成员实现）
target_link_libraries(qrcode PUBLIC bitmap)
# barcode 同理：产出的就是 bitmap_1c
target_link_libraries(barcode PUBLIC bitmap)

# png 在 bitmap 上工作，并且自己调 zlib / crc32
target_link_libraries(png PUBLIC bitmap zlib crc32)

# xkeydb 用 aes 加解密，用 sha256 + hmac 做 tag / 密钥校验，用 crc32 做无密钥校验，
# 用 compression 选定 / 注册压缩算法（内置的 zlib 通过它用），并用 fileio 整读整写文件
# （Windows 的 flush 走 kernel32 的 FlushFileBuffers，不需要额外 link）
target_link_libraries(xkeydb PUBLIC aes sha256 hmac crc32 zlib fileio compression)

# file 额外依赖 fileio
target_link_libraries(file PUBLIC fileio)

# perm 在 Windows 上使用 SID / token 查询（Advapi32）与 ShellExecuteEx 提权（Shell32）
if(WIN32)
    target_link_libraries(perm PRIVATE advapi32 shell32)
endif()

# json 额外依赖
target_link_libraries(json PUBLIC datauri)

# i18n 依赖
target_link_libraries(i18n PUBLIC json)

# JSON 扩展功能开关 (默认启用)
option(SCL2_JSON_ENABLE_EXTENSIONS "Enable JSON extensions (data URI, base64 bytearray)" ON)
target_compile_definitions(json PUBLIC
    $<$<BOOL:${SCL2_JSON_ENABLE_EXTENSIONS}>:SCL2_JSON_ENABLE_EXTENSIONS>
)

# 库列表
add_library(symmath STATIC
    src/symmath.cpp src/sym_functions.cpp src/simplify.cpp
    src/differentiate.cpp src/integrate.cpp src/taylor.cpp src/substitute.cpp src/algebra.cpp
)
target_link_libraries(symmath PUBLIC basic rational)

set(TARGET_LIST
    sha256 sha512 sha1 crc32 basic symmath indexer regexfilter
    logt logc platform perm process arguments ini abstract xml xml2 json2 encoding debug
    console aes keydb types condition filesystem datauri json toml i18n yaml settings
    fileio file resourced uri pipe serial
    network_core network_dns network_tcp network_udp network_http network_io network_ws
    bitmap qrcode barcode zlib png xkeydb
)

# 安装目标
if(WIN32)
    add_library(windigisign STATIC src/windigisign.cpp)
    target_link_libraries(windigisign PUBLIC basic platform PRIVATE wintrust crypt32)
    list(APPEND TARGET_LIST windigisign)
endif()

install(TARGETS ${TARGET_LIST}
    EXPORT ${SCL2_EXPORT_SET}
    ARCHIVE DESTINATION ${INSTALL_LIBDIR}
    LIBRARY DESTINATION ${INSTALL_LIBDIR}
    RUNTIME DESTINATION ${INSTALL_BINDIR}
    INCLUDES DESTINATION ${INSTALL_INCLUDEDIR}
)

# 为每个目标设置导出属性
foreach(target_name ${TARGET_LIST})
    target_compile_features(${target_name} PUBLIC cxx_std_23)
    if(SCL2_EVENT_SUBSYSTEM)
        # 公开传递：消费方包含适配过的头时必须是同一种语义。
        target_compile_definitions(${target_name} PUBLIC SCL2_EVENT_SUBSYSTEM)
    endif()
    # 设置不同配置的库文件位置
    # set_property(TARGET ${target_name} PROPERTY 
    #     ARCHIVE_OUTPUT_DIRECTORY_DEBUG "${CMAKE_ARCHIVE_OUTPUT_DIRECTORY_DEBUG}")
    # set_property(TARGET ${target_name} PROPERTY 
    #     ARCHIVE_OUTPUT_DIRECTORY_RELEASE "${CMAKE_ARCHIVE_OUTPUT_DIRECTORY_RELEASE}")
    # set_property(TARGET ${target_name} PROPERTY 
    #     ARCHIVE_OUTPUT_DIRECTORY_RELWITHDEBINFO "${CMAKE_ARCHIVE_OUTPUT_DIRECTORY_RELWITHDEBINFO}")
    # set_property(TARGET ${target_name} PROPERTY 
    #     ARCHIVE_OUTPUT_DIRECTORY_MINSIZEREL "${CMAKE_ARCHIVE_OUTPUT_DIRECTORY_MINSIZEREL}")

    target_include_directories(${target_name} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>
        $<INSTALL_INTERFACE:include>
    )

endforeach()

# INTERFACE-only targets 导出属性
foreach(target_name api ${INTERFACE_TARGET_LIST})
    target_compile_features(${target_name} INTERFACE cxx_std_23)
    if(SCL2_EVENT_SUBSYSTEM)
        target_compile_definitions(${target_name} INTERFACE SCL2_EVENT_SUBSYSTEM)
    endif()
    target_include_directories(${target_name} INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>
        $<INSTALL_INTERFACE:include>
    )
endforeach()

install(TARGETS api ${INTERFACE_TARGET_LIST}
    EXPORT ${SCL2_EXPORT_SET}
    INCLUDES DESTINATION ${INSTALL_INCLUDEDIR}
)


# 安装头文件
install(DIRECTORY include/
    DESTINATION ${INSTALL_INCLUDEDIR}
    FILES_MATCHING PATTERN "*.hpp" PATTERN "*.h"
)

# 安装生成的版本头文件（放入 install_dir/SharedCppLib2/）
install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/include/SharedCppLib2/
    DESTINATION ${INSTALL_INCLUDEDIR}
    FILES_MATCHING PATTERN "version.hpp"
)

# 安装导出文件
install(EXPORT ${SCL2_EXPORT_SET}
    FILE ${SCL2_EXPORT_FILE}
    NAMESPACE ${SCL2_EXPORT_NAMESPACE}
    DESTINATION ${SCL2_EXPORT_DESTINATION}
)

# 变体只由 SCL2EventSubsystem 的包负责，自己的 Config/版本文件不装。
if(NOT SCL2_EVENT_SUBSYSTEM)

# 生成配置文件
include(CMakePackageConfigHelpers)
configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Config.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/SharedCppLib2Config.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SharedCppLib2
)

# 安装配置文件
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/SharedCppLib2Config.cmake  # 安装生成的配置文件
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SharedCppLib2
)

# 安装便捷 CMake 脚本（由 Config.cmake 引入，例如 i18n_copy_lang）
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/i18n.cmake
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/resources.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SharedCppLib2
)

# resgen 的工具源码装在 resources.cmake 旁边：scl2_add_resources() 用
# CMAKE_CURRENT_LIST_DIR 找到它，因此整个包是可重定位的（拷到哪都能用）。
install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/tools/resgen.cpp
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SharedCppLib2
    RENAME resgen_tool.cpp
)

# 安装配置文件
# install(EXPORT SharedCppLib2Targets
#     FILE SharedCppLib2Config.cmake
#     NAMESPACE SharedCppLib2::
#     DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SharedCppLib2
# )

# 生成版本文件
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/SharedCppLib2ConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

# 安装版本文件
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/SharedCppLib2ConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/SharedCppLib2
)

endif()   # NOT SCL2_EVENT_SUBSYSTEM

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    option(BUILD_TESTING "Build SharedCppLib2 tests" OFF)
    if(BUILD_TESTING)
        enable_testing()
        add_subdirectory(test)
    endif()
endif()
