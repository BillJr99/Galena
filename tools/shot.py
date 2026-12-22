import sys
from PIL import Image
def load(path, scale=2):
    d = open(path, 'rb').read()
    im = Image.new('RGB', (240, 320))
    px = im.load()
    for i in range(240 * 320):
        v = d[2*i] | (d[2*i+1] << 8)
        px[i % 240, i // 240] = ((v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3)
    return im.resize((240*scale, 320*scale), Image.NEAREST)
ims = [load(p) for p in sys.argv[2:]]
w = sum(i.width for i in ims) + 12 * (len(ims) - 1)
out = Image.new('RGB', (w, ims[0].height), (60, 60, 60)); x = 0
for i in ims: out.paste(i, (x, 0)); x += i.width + 12
out.save(sys.argv[1])
