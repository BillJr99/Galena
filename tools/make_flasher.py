import base64, hashlib, os, subprocess, sys
b = open('build/wavex-dm32.bin', 'rb').read()
subprocess.check_call(['gcc', '-Isrc', '-o', 'build/layout', 'tools/layout.c'])	# no pointers or 64-bit fields: the same layout as on the radio
layout = subprocess.check_output(['build/layout']).decode()
t = open('tools/flasher-template.html').read()
# the AMBE voice parts of the page: not in this repository. With VOICE_DIR set they come from that folder (DEVELOPING.md)
voice = os.environ.get('VOICE_DIR', 'local-voice' if os.path.exists('local-voice/ambe.c') else '')	# (as the Makefile)
for mark, name, without in (('__VOICE_PICK__', 'installer_pick.html', ' This build has no AMBE voice: DMR, NXDN, YSF DN, dPMR and D-STAR calls show their IDs and text but play no voice, and PTT is refused in those modes. P25, M17 and FM have voice.</span>'),
		('__VOICE_STEP__', 'installer_step.txt', ''), ('__VOICE_CARVE__', 'installer_carve.js', ''), ('__VOICE_SLOT__', 'installer_slot.js', '  }\n')):
	t = t.replace(mark, open(os.path.join(voice, name)).read() if voice else without)
t = t.replace('__VERSION__', sys.argv[1]).replace('__B64__', base64.b64encode(b).decode()) \
     .replace('__SHA__', hashlib.sha256(b).hexdigest()).replace('__SIZE__', str(round(len(b) / 1024))) \
     .replace('__LAYOUT__', layout)
open('build/wavex-dm32-installer.html', 'w').write(t)
print('installer', len(t), layout)
