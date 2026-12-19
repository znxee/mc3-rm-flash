"""run_game.py NAME original|native ROUTE [step...]: drive the private PCSX2 clone with one of the two players.
native also puts a break instruction at the start of every function of the old player, so any use of it stops the game."""
from pathlib import Path
import sys,shutil,os,subprocess,struct,json,_winapi
r=Path(__file__).resolve().parents[1];host=Path(os.environ['HOSTFS']);name,kind,route=sys.argv[1:4]
if shutil.disk_usage((r/'runs').resolve()).free<100<<20: sys.exit('less than 100 MB free for runs')
run=r/'runs'/name;run.mkdir(parents=True);profile=run/'profile';old=Path(os.environ['PCSX2_PROFILE'])
shutil.copytree(old,profile,ignore=shutil.ignore_patterns('snaps','sstates','screenshots'))
ini=profile/'PCSX2/inis/PCSX2.ini';ini.write_text(ini.read_text(encoding='utf-8-sig').replace(str(old).replace('\\','/'),profile.as_posix()).replace('EthEnable = true','EthEnable = false'))
if os.environ.get('UI_SPEED'): ini.write_text(__import__('re').sub(r'(?m)^NominalScalar = .*$','NominalScalar = '+os.environ['UI_SPEED'],ini.read_text())) # slow enough for both players to keep the same pace
if os.environ.get('UI_128MB'): t=ini.read_text();assert 'ExtraMemory = false' in t;ini.write_text(t.replace('ExtraMemory = false','ExtraMemory = true')) # the RAM of a development console
# no run may reach a network: the clone's adapter is real and its save holds a login
assert 'EthEnable = true' not in ini.read_text()
garage=json.loads(Path(os.environ['GARAGE_STEPS']).read_text())
enter=garage[:garage.index('seek-probe left garage_configs.1.vehicle=vp_350z_04 24')]
title=['until state:41 90','wait 5','push cross state:40','wait 1','select '+os.environ.get('GAME_PROFILE','player1'),'push cross state:20','wait 2']
wheels=[x for x in garage[:garage.index('shot wheels')] if x!='expect-probe bridge.ready=1' and not x.startswith('shot ')]
wheels[wheels.index('seek-probe left garage_configs.1.vehicle=vp_350z_04 24')]='seek-probe right garage_config.vehicle=vp_350z_04 34'
# the rims of the 350Z: open the list, walk it both ways, ask, refuse, buy the sixth, look at the far end of the list
rims=wheels+['press cross','wait 6','shot list','probe list']+['press right','wait 1.5']*5+['shot sixth','press cross','wait 3','shot ask','press triangle','wait 3','shot refused','press cross','wait 3','press up','wait 1','shot yes','press cross','wait 1','shot bought','wait 4','shot after','probe bought']+['press left','wait 1.5']*6+['shot end','press left','wait 1.5','shot end2','hold right 3','wait 2','shot held','press triangle','wait 3','shot closed','probe closed']
ring=wheels+['wait 4']+[x for i in range(1,9) for x in ('press left','wait 1.5','probe left%d'%i)]+[x for i in range(1,9) for x in ('press right','wait 1.5','probe right%d'%i)] # the kinds of wheel work, one press at a time
# every section of the body shop: step to it, open it, move in it, come back
body=wheels+['press triangle','wait 3']+[x for i in range(12) for x in ('press right','wait 2','press cross','wait 4','probe in%d'%i,'shot in%d'%i,'press right','wait 2','press cross','wait 4','probe deep%d'%i,'press triangle','wait 3','probe out%d'%i,'press triangle','wait 3')]
walk=lambda n:[x for i in range(n) for x in ('press cross','wait 4','probe in%d'%i,'shot in%d'%i,'press triangle','wait 3')+('press right','wait 2')] # open and leave each entry of a list
parts=wheels+['press triangle','wait 3','press right','wait 2','press cross','wait 4','probe list','shot list']+walk(12)
shops=wheels+['press triangle','wait 3','press triangle','wait 4','probe shops','shot shops','press right','wait 2']+walk(6)
hasty=wheels[:wheels.index('seek-probe right garage_config.vehicle=vp_350z_04 34')]+[x for i in range(90) for x in ('press right','wait %.2f'%(.1+.05*(i%12)),'press right','wait 2.5','probe car')] # change cars again while the first still loads
tap=lambda b,after:['down '+b,'wait .12','up '+b,'wait %.2f'%(after/30)] # frames, at UI_SPEED=0.5
# leave a car and come back to the same model while the next one loads: with 32 MB the old one is already gone
start=wheels[:wheels.index('seek-probe right garage_config.vehicle=vp_350z_04 34')+1]
gaps=eval(os.environ.get('GAPS','range(6,70,4)'))
back=start+['wait 4']+[x for f in gaps for x in tap('right',f)+tap('left',9)+['wait 5','probe car']]
lancer=start+tap('right',9)+['wait 5']+[x for f in gaps for x in tap('right',f)+tap('right',9)*2+['wait 5','probe car']+['shot second%d'%f]*bool(os.environ.get('UI_SHOTS'))+tap('left',9)*3+['wait 5','probe car']]
routes={'hasty':hasty,'lancer':lancer,'back':back,'rims':rims,'ring':ring,'cars':wheels[:wheels.index('seek-probe right garage_config.vehicle=vp_350z_04 34')]+['seek-probe right garage_config.vehicle=none %s'%os.environ.get('CARS','140')],'body':body,'parts':parts,'shops':shops,'wheels':[x for x in wheels if not x.startswith('probe ')],'boot':['until state:41 90','wait 5','shot title','probe title','wait 10','push cross state:40','wait 3','shot main','probe main'],
 'garage':enter+['shot cars','probe cars','press right','wait 3','shot cars2','press cross','wait 2','press cross','wait 6','shot loaded','probe loaded','press triangle','wait 3','press triangle','wait 3','shot hub','press right','wait 2','press cross','wait 3','shot shops','probe shops','press cross','wait 5','shot visual','probe visual','press right','wait 2','shot visual2'],
 'race':title+['select arcade up','push cross row:players 30','wait 2','shot arcade','select =San_Diego right 24','press down','select =ordered_race right 6','push cross row:time_of_day','wait 1','shot custom','push cross start','push cross state:1 120',
   'shot loading','until state:1 300','wait 2','shot start','wait 8','hold cross 5','shot hud','probe hud','push start state:2','wait 1','shot pause','select restart_race','push cross state:1 120','wait 6','shot restart',
   'push start state:2','select next_race','push cross state:1 120','wait 3','until state:1 300','wait 5','shot next','push start state:2','select go_to_menus','push cross state:6 32','until state:6 10','select yes up 12','push cross row:players 120','until row:players 300','wait 3','shot back','probe back',
   'push triangle state:20','until state:20 30','select options','press cross','until state:7 60','wait 4','shot options','probe options'],
 'next':title+['select arcade up','push cross row:players 30','wait 2','select =San_Diego right 24','press down','select =ordered_race right 6','push cross row:time_of_day','wait 1','push cross start','push cross state:1 120','until state:1 300','wait 8',
   'push start state:2','select restart_race','push cross state:1 120','wait 3','until state:1 120','wait 6',
   'probe first','push start state:2','select next_race','push cross state:1 120','wait 3','until state:1 120','wait 6','probe next1','push start state:2','select next_race','push cross state:1 120','wait 3','until state:1 120','wait 6','probe next2','push start state:2','select next_race','push cross state:1 120','wait 3','until state:1 120','wait 6','shot next','probe next3'],
 'hud':title+['select arcade up','push cross row:players 30','wait 2','select =San_Diego right 24','press down','select =ordered_race right 6','push cross row:time_of_day','wait 1','push cross start','push cross state:1 120','until state:1 300','wait 10','hold cross 5','shot hud','wait 3','shot hud2','probe hud','push start state:2','select restart_race','push cross state:1 120','wait 12','shot again','probe again'],
 'career':title+['select career up','press cross','wait 3','shot career','select continue_career up 3','push cross state:1 120','until state:1 180','wait 12','shot cruise','probe cruise','hold cross 4','shot driving','press select','wait 3','shot map','press triangle','wait 2','push start state:2','wait 1','shot pause','probe pause',
   'press start','wait 3','shot resumed','probe end'],
 # never open Internet Play: the saved profile holds a login, two presses away from being sent
 'net':title+['wait 2','select networking down','press cross','wait 8','menu','shot net1','probe net','select lan_play down','press cross','wait 8','menu','shot net2','probe net2','press triangle','wait 5','menu','shot net3','probe net3'],
 'editor':title+['wait 2','select race_editor down','press cross','wait 10','menu','shot editor','probe editor','press triangle','wait 6','menu','shot back','select tokyo_challenge up','press cross','wait 8','menu','shot tokyo','probe tokyo'],
 'two':title+['select arcade up','push cross row:players 30','wait 2','select =San_Diego right 24','press down','select =ordered_race right 6','select players down','wait 1','press right','wait 2','menu','shot two','probe two','push cross row:time_of_day','wait 1','push cross start','push cross state:1 120','shot loading','until state:1 300','wait 10','hold cross 5','shot hud','wait 3','shot hud2','probe hud','push start state:2','wait 1','shot pause','menu','probe pause'],
 'none':[]}
steps=routes[route]+sys.argv[4:]
if route in('back','lancer'): os.environ.pop('UI_RAM_STUCK',None) # these come back to the same car on purpose
lock=host.parents[1]/'EMULATOR.lock'
with lock.open('x') as h: h.write('native UI %d'%os.getpid())
cfg=host/'MC3BOOT.INI';elf=host/'MC3.ELF';mod=host/'mods/UINATIVE.MOD';flash=host/'ASSETS/flash';saved=host/'ASSETS/flash_original'
ini0,elf0=cfg.read_bytes(),elf.read_bytes();code=1
def traps(d):
    d=bytearray(d);ph,n=struct.unpack_from('<I',d,28)[0],struct.unpack_from('<H',d,44)[0];count=0
    starts=[int(a,16) for a in json.loads((r/'emulator/functions.json').read_text())]
    entries={int(a,16) for a in __import__('re').findall(r'\{(0x20[AB]\w+),',(r/'player/src/install.cpp').read_text())}
    starts=[a for a in starts if a not in entries and not 0x20b6b0<=a<0x213438] # the rest of the old player now holds the new one
    for i in range(n):
        t,o,va,_,fs,_=struct.unpack_from('<6I',d,ph+32*i)
        for a in starts:
            if t==1 and va<=a<va+fs: struct.pack_into('<I',d,a-va+o,0x0000000D);count+=1
    print('traps',count);return bytes(d)
movie=os.environ.get('UI_MOVIE');target=r/'build/vs_vp_350z_04.pck';kept=target.read_bytes() # UI_MOVIE: another 350Z movie for this run, from rims.py
try:
    if kind=='native':
        if movie: shutil.copyfile(movie,target)
        assert not saved.exists();flash.rename(saved);_winapi.CreateJunction(str(r/'build'),str(flash)) # a link: the disks have no room for a copy
        shutil.copy2(r/'out/UINATIVE.MOD',mod);elf.write_bytes(traps(elf0))
        cfg.write_bytes(ini0.replace(b'\r\n',b'\n').replace(b'[mods]\n',b'[mods]\nmods/UINATIVE.MOD = shim_once\n',1))
    for m in Path(os.environ.get('UI_MODS',r/'none')).glob('*.MOD'): # other builds of installed mods; the clone's files are hard links, so never write into them
        (host/'mods'/m.name).rename(host/'mods'/(m.name+'.KEPT'));shutil.copy2(m,host/'mods'/m.name)
    if os.environ.get('UI_BOOT'): cfg.write_bytes(cfg.read_bytes().replace(b'\r\n',b'\n').replace(b'[boot]\n',('[boot]\n'+os.environ['UI_BOOT']+'\n').encode(),1)) # one more boot option, as hud=1
    for m in os.environ.get('UI_WITHOUT','').split(): # leave out mods, as FLOG.MOD
        t=cfg.read_bytes();n=__import__('re').sub(rb'(?m)^mods/'+m.encode()+rb' = .*\r?\n',b'',t);assert n!=t,m;cfg.write_bytes(n)
    extra=os.environ.get('UI_EXTRA') # one more module, for a diagnosis
    if extra: shutil.copy2(extra,host/'mods/UIEXTRA.MOD');cfg.write_bytes(cfg.read_bytes().replace(b'\r\n',b'\n').replace(b'[mods]\n',b'[mods]\nmods/UIEXTRA.MOD = shim_once\n',1))
    with (run/'drive.log').open('w') as log:
        code=subprocess.call([sys.executable,'-u',os.environ['PCSX2_DRIVER'],'--elf',str(host/'SLUS_213.55.ELF'),'--out',str(run),'--datapath',str(profile),'--probe-module',str(r/'emulator/probe_ui.py'),*steps],stdout=log,stderr=subprocess.STDOUT)
finally:
    target.write_bytes(kept)
    cfg.write_bytes(ini0);elf.write_bytes(elf0);shutil.rmtree(profile,ignore_errors=True)
    for m in (host/'mods').glob('*.KEPT'): m.with_suffix('').unlink(missing_ok=True);m.rename(m.with_suffix(''))
    if saved.exists():
        if flash.exists(): os.rmdir(flash) # removes only the link
        saved.rename(flash)
    mod.unlink(missing_ok=True);(host/'mods/UIEXTRA.MOD').unlink(missing_ok=True);lock.unlink()
print((run/'drive.log').read_text(errors='replace')[-1500:]);sys.exit(code)
