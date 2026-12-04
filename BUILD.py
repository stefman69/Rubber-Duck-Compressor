#!/usr/bin/env python3
"""Build a native VST3 using a dedicated dependency checkout (Python 3.8+)."""
import argparse, os, platform, shutil, subprocess, sys, traceback, threading, time, hashlib
from pathlib import Path
ROOT = Path(__file__).resolve().parent
LOG = None

def note(message):
    print(message, flush=True)
    if LOG is not None:
        LOG.write(str(message)+'\n'); LOG.flush()

def run(*args, cwd=None, timeout=None):
    command=[str(x) for x in args]
    note('+ '+subprocess.list2cmdline(command))
    # Keep the parent console visible; prevent detached blank test/compiler windows.
    flags=subprocess.CREATE_NO_WINDOW if os.name=='nt' else 0
    with subprocess.Popen(command, cwd=str(cwd or ROOT), creationflags=flags, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors='replace', bufsize=1) as child:
        timer=threading.Timer(timeout, child.kill) if timeout else None
        if timer: timer.start()
        try:
            for line in child.stdout:
                note(line.rstrip('\r\n'))
            rc=child.wait()
        finally:
            if timer: timer.cancel()
    if rc:
        raise subprocess.CalledProcessError(rc, command)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--revision', help='Optional iPlug2 git tag or commit for a new checkout')
    parser.add_argument('--dsp-only', action='store_true', help='Run standalone C++ DSP tests without downloading anything')
    parser.add_argument('--no-install', action='store_true', help='Build and validate without installing')
    parser.add_argument('--generator', help='Override CMake generator')
    args=parser.parse_args()
    if not shutil.which('cmake'): raise RuntimeError('Install CMake and a native C++ compiler first.')
    win=platform.system()=='Windows'
    gen=args.generator or ('Visual Studio 17 2022' if win else 'Ninja')
    flags=['-G',gen]
    if win and gen.startswith('Visual Studio'): flags+=['-A','x64']
    run(sys.executable,ROOT/'Tools'/'EMBED_DUCK.py')
    run(sys.executable,ROOT/'Tools'/'EMBED_BATH_ART.py')
    run(sys.executable,ROOT/'Tests'/'test_packaging.py')
    run(sys.executable,ROOT/'Tests'/'test_mouse_adapter.py')
    note('STAGE 1/5: Configure and compile standalone tests')
    tests=ROOT/'build-dsp'
    run('cmake','-S',ROOT,'-B',tests,*flags,'-DCMAKE_BUILD_TYPE=Release','-DMB4_PLUGIN=OFF')
    run('cmake','--build',tests,'--config','Release','--target','mb4_tests','mb4_telemetry_tests','mb4_learn_tests','mb4_r006_tests','mb4_ui_contract_tests','mb4_focus_tests','mb4_r009_tests','mb4_auto_tests','mb4_r013_tests','mb4_brand_tests','mb4_r019_tests','mb4_flat_focus_tests','mb4_rounded_focus_tests','mb4_r021_tests','mb4_r022_tests','mb4_r023_tests','mb4_r025_tests','mb4_r027_tests','mb4_r028_tests','mb4_r029_tests')
    note('STAGE 2/5: Run every standalone test (verbose output)')
    run('ctest','--test-dir',tests,'-C','Release','--verbose','--output-on-failure')
    if args.dsp_only:
        note('PASS MB4 STANDALONE TESTS'); return
    note('STAGE 3/5: Prepare iPlug2 and VST3 SDK')
    framework=ROOT/'deps'/'iPlug2'
    note('Independent dependency directory: '+str(framework))
    if not framework.exists():
        framework.parent.mkdir(exist_ok=True)
        run('git','clone','--progress','--recursive','https://github.com/iPlug2/iPlug2.git',framework)
        if args.revision:
            run('git','checkout',args.revision,cwd=framework)
            run('git','submodule','update','--init','--recursive',cwd=framework)
    elif args.revision:
        raise RuntimeError('--revision applies only to a new dedicated checkout; existing checkout left unchanged.')
    if not (framework/'iPlug2.cmake').is_file(): raise RuntimeError('Current CMake-enabled iPlug2 checkout required.')
    sdk=framework/'Dependencies'/'IPlug'/'VST3_SDK'
    if not (sdk/'pluginterfaces'/'vst'/'ivstaudioprocessor.h').is_file():
        bash=shutil.which('bash')
        if win:
            for base in (os.environ.get('ProgramFiles','C:/Program Files'),os.environ.get('ProgramFiles(x86)','C:/Program Files (x86)')):
                candidate=Path(base)/'Git'/'bin'/'bash.exe'
                if candidate.is_file(): bash=str(candidate);break
        if not bash: raise RuntimeError('Install Git Bash (Windows) or bash to download the SDK.')
        run(bash,'./download-vst3-sdk.sh',cwd=sdk.parent)
    if win: run(sys.executable,ROOT/'Tools'/'PatchMouse.py',framework)
    example=framework/'Examples'/'IPlugSideChain'/'resources'
    if not (example/'fonts'/'Roboto-Regular.ttf').is_file(): raise RuntimeError('iPlug2 sidechain example resources missing.')
    # Use the normal iPlug2 resource loader, not its inherited memory-bitmap overload.
    dest=ROOT/'resources';shutil.copytree(example,dest,dirs_exist_ok=True)
    for p in list(dest.rglob('*')):
        if p.is_file() and p.suffix.lower() in {'.plist','.rc','.h','.xml','.json','.txt'}:
            text=p.read_text(encoding='utf-8-sig',errors='strict')
            p.write_text(text.replace('IPlugSideChain','RubberDuck').replace('AcmeInc','RubberDuck'),encoding='utf-8')
    for p in sorted(dest.rglob('*'),key=lambda p:len(p.parts),reverse=True):
        if 'IPlugSideChain' in p.name:p.rename(p.with_name(p.name.replace('IPlugSideChain','RubberDuck')))
    images=dest/'images';images.mkdir(exist_ok=True)
    for name in ('duck.png','bath-tiles.png','soap-bubble.png'):
        shutil.copy2(ROOT/'Assets'/name,images/name)
    if win:
        from Tools.WindowsResources import write_resource_script
        rc=write_resource_script(dest)
        note('Native resource script: '+str(rc))
        note(rc.read_text(encoding='utf-8').rstrip())
    note('STAGE 4/5: Configure and compile native VST3 (no auto deployment)')
    build=ROOT/'build-vst3'
    run('cmake','-S',ROOT,'-B',build,*flags,'-DCMAKE_BUILD_TYPE=Release','-DMB4_PLUGIN=ON','-DIPLUG_DEPLOY_PLUGINS=OFF',f'-DIPLUG2_DIR:PATH={framework.as_posix()}')
    run('cmake','--build',build,'--config','Release','--target','RubberDuck-vst3')
    raw=build/'out'/'RubberDuck.vst3'
    if not (raw/'Contents').is_dir(): raise RuntimeError('Compiled VST3 bundle missing: '+str(raw))
    if not win:
        note('VST3 BUNDLE: '+str(raw));note('Non-Windows native bundle created; Windows-only smoke/deployment skipped.');return
    from Tools.Package import stage_bundle, install_bundle
    output=ROOT/'dist'/'Rubber Duck.vst3'
    binary=stage_bundle(raw,output,images,dest/'fonts'/'Roboto-Regular.ttf',framework)
    note('STAGE 5/5: Validate complete Windows VST3 before deployment')
    from Tools.NativeResources import register_and_verify
    register_and_verify(binary, note=note)
    run('cmake','--build',build,'--config','Release','--target','rubber_duck_native_check')
    checks=list(build.rglob('rubber_duck_native_check.exe'))
    if not checks: raise RuntimeError('Native smoke executable missing')
    if os.environ.get('GITHUB_ACTIONS')=='true':
        import tempfile, urllib.request
        version='26.3.1'
        expected='64e84cf13d67dd354640bf443ed0445e6a83afd06a5729f0750b3744d633b3f1'
        url=f'https://github.com/pal1000/mesa-dist-win/releases/download/{version}/mesa3d-{version}-release-msvc.7z'
        seven=shutil.which('7z') or str(Path(os.environ.get('ProgramFiles','C:/Program Files'))/'7-Zip'/'7z.exe')
        with tempfile.TemporaryDirectory(prefix='rubber-duck-ci-gl-') as tmp:
            tmp=Path(tmp)
            archive=tmp/'mesa.7z'
            unpack=tmp/'unpacked'
            note('CI native editor: downloading pinned Mesa '+version)
            urllib.request.urlretrieve(url,archive)
            if hashlib.sha256(archive.read_bytes()).hexdigest()!=expected:
                raise RuntimeError('CI Mesa SHA256 mismatch')
            run(seven,'x',archive,'-o'+str(unpack),'-y',timeout=180)
            candidates=[p for p in unpack.rglob('opengl32.dll') if p.parent.name.lower()=='x64']
            if len(candidates)!=1:
                raise RuntimeError('Expected one Mesa x64 OpenGL runtime')
            mesa=candidates[0].parent
            for name in ('opengl32.dll','libgallium_wgl.dll'):
                shutil.copy2(mesa/name,checks[0].parent/name)
            for name in ('libglapi.dll','dxil.dll'):
                if (mesa/name).is_file():
                    shutil.copy2(mesa/name,checks[0].parent/name)
        os.environ['GALLIUM_DRIVER']='llvmpipe'
        os.environ['LIBGL_ALWAYS_SOFTWARE']='1'
        note('CI native editor: Mesa llvmpipe beside smoke host only')
    run(checks[0],binary,timeout=60)
    commit=subprocess.check_output(['git','rev-parse','HEAD'],cwd=framework,text=True).strip()
    (build/'RUBBER_DUCK_BUILD_RECEIPT.txt').write_text('iPlug2 commit: '+commit+'\nPlatform: '+platform.platform()+'\nBundle: '+str(output)+'\nSHA256: '+hashlib.sha256(binary.read_bytes()).hexdigest()+'\nNative smoke: PASS\n',encoding='utf-8')
    note('VST3 BUNDLE: '+str(output))
    if not args.no_install:
        installed,backups=install_bundle(output,Path(os.environ['LOCALAPPDATA'])/'Programs'/'Common'/'VST3',ROOT/'previous-plugins')
        note('INSTALLED: '+str(installed))
        for b in backups:note('Previous plugin backed up outside scan folder: '+str(b))
        system=Path(os.environ.get('CommonProgramFiles','C:/Program Files/Common Files'))/'VST3'/'MB4Dynamics.vst3'
        if system.exists():note('NOTICE: legacy system-wide copy still exists: '+str(system)+' (back it up outside VST3 scan paths)')
    note('PASS RUBBER DUCK VST3 BUILD AND NATIVE LOAD')
if __name__=='__main__':
    with (ROOT/'BUILD_LOG.txt').open('w', encoding='utf-8') as LOG:
        note('Rubber Duck R029 build / '+platform.platform())
        try: main()
        except Exception as exc:
            note(traceback.format_exc());note('BUILD STOP: '+str(exc)); note('Build log: '+str(ROOT/'BUILD_LOG.txt'));sys.exit(1)
