#include "worker.cpp"
#include <sys/wait.h>
#include <sys/stat.h>
#include <signal.h>
static volatile sig_atomic_t stopping = 0;
static void stop(int) {
    stopping = 1;
}
static void pause_ms(int n) {
    this_thread::sleep_for(chrono::milliseconds(n));
}
#ifdef TEST_PC
const char *state = "state", *fw = "firmware", *taint = "tainted", *tty = "tty";
#else
const char *state = "/sys/class/remoteproc/remoteproc0/state",
           *fw = "/sys/class/remoteproc/remoteproc0/firmware", *taint = "/proc/sys/kernel/tainted",
           *tty = "/dev/ttyRPMSG0";
#endif
static bool healthy() {
    unsigned long flags = 0;
    return bool(ifstream(taint) >> flags) && !(flags & 128UL);
}
static bool ready() {
    struct stat s{};
    string a, b;
    ifstream(state) >> a;
    ifstream(fw) >> b;
    return a == "running" && b == "moteur_optimisation.elf" && stat(tty, &s) == 0 &&
           S_ISCHR(s.st_mode);
}
static bool wait_ready() {
    for (int i = 0; i < 80 && !stopping; i++) {
        if (!healthy()) {
            cerr << "État du noyau invalide ou Oops détecté. Relance interdite." << endl;
            return false;
        }
        if (ready())
            return true;
        if (!i)
            cerr << "Attente du M4 et de ttyRPMSG0 (20 s maximum)" << endl;
        pause_ms(250);
    }
    return false;
}
static int collect(pid_t pid) {
    int status = 0;
    auto r = waitpid(pid, &status, WNOHANG);
    if (!r || (r < 0 && errno == EINTR))
        return -1;
    return r < 0 ? 126 : WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
static bool finish(pid_t pid, int grace) {
    for (int i = 0; i < grace + 40; i++) {
        if (collect(pid) >= 0)
            return true;
        if (i == grace)
            kill(pid, SIGTERM);
        if (i == grace + 25)
            kill(pid, SIGKILL);
        pause_ms(50);
    }
    return false;
}
static int session(const char *gui, bool simulate) {
    int f[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, f))
        return 2;
    pid_t ui = fork();
    if (ui == 0) {
        close(client);
        close(f[1]);
        if (dup2(f[0], 0) < 0)
            _exit(126);
        close(f[0]);
        execl(gui, gui, (char *)nullptr);
        _exit(127);
    }
    close(f[0]);
    if (ui < 0) {
        close(f[1]);
        return 2;
    }
    pid_t worker = fork();
    if (worker == 0) {
        signal(SIGINT, SIG_IGN);
        signal(SIGTERM, SIG_DFL);
        signal(SIGPIPE, SIG_IGN);
        if (dup2(f[1], 1) < 0)
            _exit(126);
        close(f[1]);
        char *args[] = {nullptr, const_cast<char *>(tty), nullptr};
        _exit(replay(2, args, simulate));
    }
    close(client);
    close(f[1]);
    if (worker < 0) {
        finish(ui, 0);
        return 2;
    }
    int rc = -1;

    for (;;) {
        if (rc < 0)
            rc = collect(worker);
        int display = collect(ui);
        if (stopping || display >= 0) {
            if (display < 0)
                finish(ui, 0);
            if (rc < 0 && !finish(worker, 55))
                cerr << "Processus bloqué. Ne pas arrêter le M4." << endl;
            if (rc < 0 || stopping || display != 0)
                return 3;
            return rc == 75 ? 3 : rc;
        }
        if (rc == 75) {
            cerr << "Interruption RPMsg. Processus de calcul terminé." << endl;
            for (int i = 0; i < 20; i++) {
                if (stopping) {
                    finish(ui, 0);
                    return 3;
                }
                if (collect(ui) >= 0)
                    return 3;
                pause_ms(50);
            }
            return finish(ui, 0) ? 75 : 3;
        }
        pause_ms(50);
    }
}
int main(int argc, char **argv) {
    if (argc == 2 && string(argv[1]) == "--check")
        return replay(argc, argv, false);
    if (argc != 4)
        return 2;
    int lock = open("/tmp/moteur-ihm63.lock", O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB)) {
        cerr << "Instance déjà active ou verrou inaccessible" << endl;
        return 2;
    }
    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    signal(SIGHUP, stop);
    if (!wait_ready()) {
        cerr << "Vérifier moteur_optimisation.elf et /dev/ttyRPMSG0" << endl;
        return 4;
    }
    try {
        client = acceptPC(argv[2], argv[3]);
    } catch (const exception &e) {
        cerr << e.what() << endl;
        return 2;
    }
    if (client < 0)
        return 5;
    return session(argv[1], false);
}
