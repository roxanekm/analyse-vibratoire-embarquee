from pathlib import Path
import sys

s = Path(sys.argv[1]).read_bytes().decode("latin1").replace("\r\n", "\n")


def cut(start, end, repl):
    global s
    a = s.index(start)
    b = s.index(end, a + len(start))
    s = s[:a] + repl + "\n" + s[b:]


cut(
    "__IO FlagStatus VirtUart0RxMsg",
    "void SystemClock_Config(void);",
    '#include "FreeRTOS.h"\n#include "task.h"\n#include "av.h"\n#include <string.h>\nstatic void av_start(void);',
)
cut("void IdleTask(void *argument);", "int main(void)", "")
cut(
    "osKernelInitialize();",
    "osKernelStart();",
    "if (osKernelInitialize()!=osOK) Error_Handler();\n  av_start();",
)
cut("void IdleTask(void *argument)", "void SystemClock_Config(void)", '#include "tasks.inc"')
Path("build/main_av.c").write_bytes(s.encode("latin1"))
