# regenerates src/assets.h from the files in assets/ (run from the project root)
files = ["logo.png", "icon.png", "ui.ttf", "uireg.ttf", "title.ttf"]
out = []
for f in files:
    d = open("assets/" + f, "rb").read(); n = f.replace(".", "_")
    out.append(f"static const unsigned char {n}[] = {{{','.join(str(b) for b in d)}}};\nstatic const int {n}_len = {len(d)};\n")
open("src/assets.h", "w").write("\n".join(out))
print("ok")
