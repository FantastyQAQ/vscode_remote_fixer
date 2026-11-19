QT       += core gui widgets network

TARGET    = vscode_remote_fixer
TEMPLATE  = app
CONFIG   += c++17

# 源码与头文件统一放在 user 目录下
SOURCES += user/src/main.cpp \
           user/src/main_window.cpp \
           user/src/theme.cpp \
           user/src/about_dialog.cpp \
           user/src/update_notes_dialog.cpp \
           user/src/vscode_env.cpp \
           user/src/ssh_runner.cpp \
           user/src/downloader.cpp \
           user/src/fixer.cpp \
           user/src/online_update_dialog.cpp \
           user/src/update_manifest.cpp \
           user/src/update_verifier.cpp \
           user/src/update_downloader.cpp \
           user/src/update_applier.cpp

HEADERS += user/inc/main_window.h \
           user/inc/theme.h \
           user/inc/app_info.h \
           user/inc/about_dialog.h \
           user/inc/update_notes_dialog.h \
           user/inc/vscode_env.h \
           user/inc/ssh_runner.h \
           user/inc/downloader.h \
           user/inc/fixer.h \
           user/inc/repair_types.h \
           user/inc/online_update_dialog.h \
           user/inc/update_config.h \
           user/inc/update_manifest.h \
           user/inc/update_verifier.h \
           user/inc/update_downloader.h \
           user/inc/update_applier.h

# Windows CNG（bcrypt）用于在线更新清单的 RSA 验签，不引入 OpenSSL
LIBS += -lbcrypt

# 主题资源（下拉箭头 SVG 等，QSS 里的 image: url 依赖）
RESOURCES += icon/theme.qrc

# 说明文档资源（「更新说明」窗口读取 :/docs/README.zh_CN.md）
RESOURCES += resources.qrc

# 头文件搜索路径（源文件中 #include "main_window.h" 依赖此配置）
INCLUDEPATH += user/inc

# 应用程序图标（编译进 exe，窗口/任务栏图标自动继承）
RC_FILE += vscode_remote_fixer_resource.rc

# 版本资源（.rc）也要 include user/inc/app_info.h，windres 需要这个搜索路径
RC_INCLUDEPATH += user/inc

# qmake 生成的规则只让 res.o 依赖 .rc 文件本身，app_info.h 改动不会触发版本资源重建，
# 会导致 exe 属性里的版本号滞后于窗口标题。这里在链接前始终重新生成一次资源对象，
# 保证「改一处、全都一致」。$(RES_FILE) 是 Makefile 里的变量，由 make 展开。
QMAKE_PRE_LINK += $$QMAKE_RC -i $$RC_FILE -o $(RES_FILE) --include-dir=$$PWD --include-dir=$$PWD/user/inc
