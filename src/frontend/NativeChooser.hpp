#pragma once
// GTK's native desktop chooser, runtime-loaded without GTK development headers.
// Modeled directly after CipherSMS's NativeChooser.hpp.
#include <dlfcn.h>
#include <filesystem>
#include <vector>
#include <string>
#include <cerrno>
#include <spawn.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace ngpui {

struct NativeChoice {
    enum Result { Selected, Cancelled, Unavailable } result = Unavailable;
    std::filesystem::path path;
};

// Only the short-lived helper process initializes GTK.
class GtkChooser {
    void* lib = nullptr;
    bool tried = false, ready = false;
    int (*init)(int*, char***) = nullptr;
    void* (*create)(const char*, void*, int, const char*, const char*) = nullptr;
    int (*run)(void*) = nullptr;
    void (*destroy)(void*) = nullptr;
    void (*hide)(void*) = nullptr;
    int (*eventsPending)() = nullptr;
    int (*iterate)(int) = nullptr;
    void* (*defaultDisplay)() = nullptr;
    void (*displaySync)(void*) = nullptr;
    int (*setFolder)(void*, const char*) = nullptr;
    void (*setLocal)(void*, int) = nullptr;
    char* (*filename)(void*) = nullptr;
    void* (*filterNew)() = nullptr;
    void (*filterName)(void*, const char*) = nullptr;
    void (*filterPattern)(void*, const char*) = nullptr;
    void (*addFilter)(void*, void*) = nullptr;
    void (*modal)(void*, int) = nullptr;
    void (*freeString)(void*) = nullptr;
    void (*unref)(void*) = nullptr;
    template<class T>
    bool symbol(T& fn, const char* name) {
        fn = reinterpret_cast<T>(dlsym(lib, name));
        return fn != nullptr;
    }

public:
    bool available() {
        if (tried) return ready;
        tried = true;
        lib = dlopen("libgtk-3.so.0", RTLD_NOW | RTLD_LOCAL);
        if (!lib) return false;
        ready = symbol(init, "gtk_init_check") &&
                symbol(create, "gtk_file_chooser_native_new") &&
                symbol(run, "gtk_native_dialog_run") &&
                symbol(destroy, "gtk_native_dialog_destroy") &&
                symbol(hide, "gtk_native_dialog_hide") &&
                symbol(eventsPending, "gtk_events_pending") &&
                symbol(iterate, "gtk_main_iteration_do") &&
                symbol(defaultDisplay, "gdk_display_get_default") &&
                symbol(displaySync, "gdk_display_sync") &&
                symbol(setFolder, "gtk_file_chooser_set_current_folder") &&
                symbol(setLocal, "gtk_file_chooser_set_local_only") &&
                symbol(filename, "gtk_file_chooser_get_filename") &&
                symbol(filterNew, "gtk_file_filter_new") &&
                symbol(filterName, "gtk_file_filter_set_name") &&
                symbol(filterPattern, "gtk_file_filter_add_pattern") &&
                symbol(addFilter, "gtk_file_chooser_add_filter") &&
                symbol(modal, "gtk_native_dialog_set_modal") &&
                symbol(freeString, "g_free") &&
                symbol(unref, "g_object_unref") &&
                init(nullptr, nullptr);
        return ready;
    }

    NativeChoice choose(const char* title, const std::filesystem::path& initial, bool folders,
                        const std::vector<const char*>& patterns = {}, bool save = false) {
        if (!available()) return {};
        // GTK_FILE_CHOOSER_ACTION_OPEN = 0, SAVE = 1, SELECT_FOLDER = 2
        int action = folders ? 2 : (save ? 1 : 0);
        const char* accept = folders ? "Select Folder" : (save ? "Save" : "Open");
        void* dialog = create(title, nullptr, action, accept, "Cancel");
        if (!dialog) return {};
        modal(dialog, 1);
        setLocal(dialog, 1);
        if (!initial.empty()) setFolder(dialog, initial.c_str());
        if (!folders && !patterns.empty()) {
            auto* filter = filterNew();
            filterName(filter, "Supported files");
            for (auto* pattern : patterns) filterPattern(filter, pattern);
            addFilter(dialog, filter);
            filter = filterNew();
            filterName(filter, "All files");
            filterPattern(filter, "*");
            addFilter(dialog, filter);
        }
        NativeChoice result{NativeChoice::Cancelled, {}};
        if (run(dialog) == -3) {
            if (char* name = filename(dialog)) {
                result = {NativeChoice::Selected, name};
                freeString(name);
            }
        }
        hide(dialog);
        destroy(dialog);
        unref(dialog);
        for (int i = 0; i < 64 && eventsPending(); ++i) iterate(0);
        if (auto* display = defaultDisplay()) displaySync(display);
        return result;
    }
};

// Private helper protocol: one status byte, then the exact path bytes.
inline constexpr int chooserReplyFd = 3;

inline bool writeChooserReply(int fd, const NativeChoice& result) {
    std::string reply(1, result.result == NativeChoice::Selected ? 'S'
                         : result.result == NativeChoice::Cancelled ? 'C' : 'U');
    if (result.result == NativeChoice::Selected) reply += result.path.native();
    size_t sent = 0;
    while (sent < reply.size()) {
        auto n = ::write(fd, reply.data() + sent, reply.size() - sent);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        sent += size_t(n);
    }
    return true;
}

inline NativeChoice decodeChooserReply(const std::string& reply, bool exitedCleanly) {
    if (!exitedCleanly || reply.empty()) return {};
    if (reply == "C") return {NativeChoice::Cancelled, {}};
    if (reply[0] == 'S' && reply.size() > 1 && reply.find('\0') == std::string::npos)
        return {NativeChoice::Selected, reply.substr(1)};
    return {};
}

inline int runNativeChooserHelper(int argc, char** argv) {
    if (argc < 5) return 2;
    if (fcntl(chooserReplyFd, F_SETFD, FD_CLOEXEC) < 0) return 2;
    std::vector<const char*> patterns;
    for (int i = 5; i < argc; ++i) patterns.push_back(argv[i]);
    std::string mode = argv[4];
    GtkChooser gtk;
    const auto choice = gtk.choose(argv[2], argv[3], mode == "folder", patterns, mode == "save");
    return writeChooserReply(chooserReplyFd, choice) ? 0 : 1;
}

class NativeChooser {
public:
    NativeChoice choose(const char* title, const std::filesystem::path& initial, bool folders,
                        const std::vector<const char*>& patterns = {}, bool save = false) {
        std::vector<std::string> args{
            "/proc/self/exe", "--native-chooser-helper", title, initial.native(),
            folders ? "folder" : (save ? "save" : "file")
        };
        for (auto* pattern : patterns) args.emplace_back(pattern);
        std::vector<char*> argv;
        for (auto& arg : args) argv.push_back(arg.data());
        argv.push_back(nullptr);
        int fds[2];
        if (pipe2(fds, O_CLOEXEC) != 0) return {};
        posix_spawn_file_actions_t actions;
        if (posix_spawn_file_actions_init(&actions) != 0) {
            close(fds[0]);
            close(fds[1]);
            return {};
        }
        int err = posix_spawn_file_actions_addclose(&actions, fds[0]);
        if (!err) err = posix_spawn_file_actions_adddup2(&actions, fds[1], chooserReplyFd);
        if (!err && fds[1] != chooserReplyFd) err = posix_spawn_file_actions_addclose(&actions, fds[1]);
        pid_t child = -1;
        if (!err) err = posix_spawn(&child, argv[0], &actions, nullptr, argv.data(), environ);
        posix_spawn_file_actions_destroy(&actions);
        close(fds[1]);
        if (err) {
            close(fds[0]);
            return {};
        }
        std::string reply;
        char buffer[4096];
        bool readOK = true;
        for (;;) {
            auto n = ::read(fds[0], buffer, sizeof buffer);
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) { readOK = false; break; }
            if (n == 0) break;
            if (reply.size() + size_t(n) > 1024 * 1024) { readOK = false; break; }
            reply.append(buffer, size_t(n));
        }
        close(fds[0]);
        int status = 0;
        pid_t waited;
        do { waited = waitpid(child, &status, 0); } while (waited < 0 && errno == EINTR);
        return decodeChooserReply(reply, readOK && waited == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
};

} // namespace ngpui
