"""Draw the working-directory example in the Shell tutorial."""

from render_bios import (Figure, WHITE, NAVY, MUTED, BLUE, BLUE_LIGHT,
                         TEAL, TEAL_LIGHT, ORANGE, ORANGE_LIGHT)


def paths():
    f = Figure(1440, 565, "在 /work 里，怎样找到根目录下的 pid.elf？",
               "先看路径的第一个字符。以 / 开头就从根目录出发，其余路径从当前目录出发。", WHITE)
    f.rect(70, 175, 380, 250, BLUE_LIGHT, BLUE)
    f.center((70, 175, 380, 250), "根目录 /", 26, BLUE, True)
    f.rect(70, 350, 380, 425, TEAL_LIGHT, TEAL)
    f.center((70, 350, 380, 425), "当前目录 /work", 26, TEAL, True)
    f.arrow([(175, 254), (175, 344)], TEAL, 3)
    f.text(95, 287, "work", 21, TEAL, mono=True)
    f.arrow([(275, 346), (275, 256)], ORANGE, 4)
    f.text(303, 287, "..", 26, ORANGE, True, True)
    f.rect(610, 175, 910, 250, BLUE_LIGHT, BLUE)
    f.center((610, 175, 910, 250), "pid.elf", 26, BLUE, True, True)
    f.arrow([(385, 212), (602, 212)], BLUE, 3)
    f.rect(610, 350, 910, 425, TEAL_LIGHT, TEAL)
    f.center((610, 350, 910, 425), "a.txt", 26, TEAL, True, True)
    f.arrow([(385, 388), (602, 388)], TEAL, 3)
    f.text(1010, 178, "run /pid.elf", 24, BLUE, True, True)
    f.text(1010, 220, "run ../pid.elf", 24, ORANGE, True, True)
    f.text(1010, 353, "cat /work/a.txt", 24, BLUE, True, True)
    f.text(1010, 395, "cat ./a.txt", 24, TEAL, True, True)
    f.text(70, 483, "两条 run 命令找到同一个程序，两条 cat 命令找到同一个文件。", 25, NAVY, True)
    f.text(70, 525, "单个点 . 表示当前目录，两个点 .. 表示上一级目录。", 22, MUTED)
    f.save("shell-paths.png")


if __name__ == "__main__":
    paths()
