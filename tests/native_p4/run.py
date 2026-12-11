#!/usr/bin/env python3
"""Offline LVGL framebuffer test of the current P4 UI, with no display/ESP I/O."""
import argparse,concurrent.futures,os,pathlib,runpy,struct,subprocess,tempfile,zlib
root=pathlib.Path(__file__).resolve().parents[2]
ap=argparse.ArgumentParser(description=__doc__)
ap.add_argument('--lvgl',type=pathlib.Path,default=pathlib.Path(os.environ.get('LVGL_DIR','/home/ant/Arduino/libraries/lvgl')))
ap.add_argument('--work-dir', type=pathlib.Path)
ap.add_argument('--screenshots', type=pathlib.Path, default=root/'docs/operator-tests/screenshots')
args=ap.parse_args()
temporary=tempfile.TemporaryDirectory(prefix='p4-native-') if args.work_dir is None else None
work=(args.work_dir or pathlib.Path(temporary.name)).resolve()
work.mkdir(parents=True,exist_ok=True)
os.environ['P4_NATIVE_WORK_DIR']=str(work)
runpy.run_path(str(root/'tests/native_p4/prepare.py'))
src=args.lvgl/'src';out=work/'p4-operator-native-objects';out.mkdir(exist_ok=True)
common=['-DCONFIG_IDF_TARGET_ESP32P4','-DLV_CONF_INCLUDE_SIMPLE','-I'+str(root/'firmware/t1n_obd'),'-I'+str(root/'tests/native_p4')]
config=(root/'firmware/t1n_obd/lv_conf.h').stat().st_mtime

def compile_c(p):
 o=out/(str(p.relative_to(src)).replace('/','_')+'.o')
 if not o.exists() or o.stat().st_mtime<max(config,p.stat().st_mtime):subprocess.run(['gcc','-w','-O1',*common,'-c',str(p),'-o',str(o)],check=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:list(pool.map(compile_c,src.rglob('*.c')))
# Generated dashboard digit fonts are firmware sources, not LVGL library files.
for p in (root/'firmware/t1n_obd').glob('p4_font_dash_*.c'):
 o=out/('firmware_'+p.stem+'.o')
 if not o.exists() or o.stat().st_mtime<max(config,p.stat().st_mtime):subprocess.run(['gcc','-w','-O1',*common,'-I'+str(args.lvgl),'-c',str(p),'-o',str(o)],check=True)
subprocess.run(['g++','-w','-O1',*common,'-I'+str(args.lvgl),str(work/'p4-operator-native.cpp'),str(root/'firmware/t1n_obd/p4_lvgl_memory.cpp'),*map(str,out.glob('*.o')),'-lm','-o',str(work/'p4-operator-native')],check=True)
# Synthetic fault reference for the Faults page (never the private manuals).
import importlib.util,sys
sys.path.insert(0,str(root/'scripts'))
spec=importlib.util.spec_from_file_location('dtc_pack_test',root/'tests/dtc_pack.py');fixture=importlib.util.module_from_spec(spec);spec.loader.exec_module(fixture)
reference=work/'dtc-reference';reference.mkdir(exist_ok=True)
for old in reference.glob('*.json'):old.unlink()
fixture.write_fixture(reference)
(work/'dtc-pack.bin').write_bytes(fixture.build_dtc_pack.build(reference)[0])
os.environ['P4_NATIVE_DTC_PACK']=str(work/'dtc-pack.bin')
subprocess.run([str(work/'p4-operator-native')],check=True,timeout=30)
subprocess.run([str(work/'p4-operator-native')],check=True,timeout=30,env={**os.environ,'P4_NATIVE_NO_PSRAM':'1'})
subprocess.run([str(work/'p4-operator-native')],check=True,timeout=30,env={**os.environ,'P4_NATIVE_NO_UI_MEMORY':'1'})
for p in work.glob('p4-test-*.ppm'):
 _,dimensions,_,body=p.read_bytes().split(b'\n',3);w,h=map(int,dimensions.split())
 def chunk(k,x):return struct.pack('>I',len(x))+k+x+struct.pack('>I',zlib.crc32(k+x)&0xffffffff)
 image=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(b''.join(b'\0'+body[y*w*3:(y+1)*w*3] for y in range(h))))+chunk(b'IEND',b'')
 d=args.screenshots;d.mkdir(parents=True,exist_ok=True);(d/(p.stem+'.png')).write_bytes(image)
print('Software framebuffer screenshots saved; no physical-display verification implied.')
