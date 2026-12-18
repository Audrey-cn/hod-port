"""Build-time QA input only. No device files, runtime paths or shell controls."""
from pathlib import Path
print("static const char* const routes24[]={nullptr,")
for i in range(1,11):
    tape=Path(f"campaign/tapes/s{i}.rle").read_text()
    if any(c not in '0123456789 \t\n' for c in tape):raise ValueError(i)
    print('R"rle('+tape+')rle",')
print("};")
