#!/usr/bin/env python3
"""Build a native VST3 using a dedicated dependency checkout (Python 3.8+)."""
import argparse, os, platform, shutil, subprocess, sys, traceback, threading, time, hashlib, re, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent
LOG = None
# Framework revision from successful R029 Windows native smoke receipt.
DEFAULT_IPLUG2_REVISION = "1e2247f22cfd6091c371e974104644ef71a9e64f"
# This SDK root has the same gitlinks as the successful R029 native build log.
DEFAULT_VST3_SDK_REVISION = "3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96"
SDK_SUBMODULES = {
    'pluginterfaces':'4f547e8e102b47de4a8b8aaf343c73b700786372',
    'base':'fcf9da0bd27a16f7f03773a3a39822f28f5c8477',
    'public.sdk':'586dc5e6c8012c3e4b01c79389375cbe96bdb1da',
    'cmake':'054c9143cbb8d47fc4694e473f2ee3b4d951a8f5',
}
ASSET_BLOB_HASHES = {
    'duck.png':'3a4e40b6616cb08e81ea537f0cd7c1a25568dd0d',
    'bath-tiles.png':'da680601d8d6c4314694bcd0f68b882f9aea04a3',
    'soap-bubble.png':'c28a3a831c7961a2f72d9f29114ac67b9eecd304',
}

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

def check_source():
    """Verify authored inputs before generators, CMake or network access."""
    # Source references in the root CMake manifest are deliberately strict.
    # Generated UI headers and resources are built by the existing generators.
    cmake=(ROOT/'CMakeLists.txt').read_text(encoding='utf-8')
    generated={'UI/DuckAsset.h','UI/BathArt.h'}
    required={p for p in re.findall(r'(?:Tests|Tools|DSP|UI)/[A-Za-z0-9_.\-/]+',cmake) if p not in generated}
    required.update(('MB4Dynamics.cpp','MB4Dynamics.h','config.h','Tools/EMBED_DUCK.py','Tools/EMBED_BATH_ART.py','Tests/test_packaging.py','Tests/test_mouse_adapter.py','Assets/duck.png','Assets/bath-tiles.png','Assets/soap-bubble.png','Tools/PatchMouse.py','Tools/WindowsResources.py','Tools/Package.py','Tools/NativeResources.py'))
    missing=sorted(p for p in required if not (ROOT/p).is_file())
    if missing:
        note('Missing authored source inputs:')
        for p in missing: note('  '+p)
        raise RuntimeError(f'{len(missing)} required source files missing. Restore the full repository; --review-only is not a native build.')
    for name,expected in ASSET_BLOB_HASHES.items():
        data=(ROOT/'Assets'/name).read_bytes()
        actual=hashlib.sha1(f'blob {len(data)}\0'.encode()+data).hexdigest()
        if actual!=expected: raise RuntimeError('Original artwork hash mismatch: '+name)
    note(f'PASS authored-source inventory ({len(required)} files) and 3 original asset hashes; compile and native validation still required')

def checked_git_head(root):
    root=Path(root).resolve()
    if not (root/'.git').exists(): raise RuntimeError('Not an independent Git checkout: '+str(root))
    top=subprocess.check_output(['git','rev-parse','--show-toplevel'],cwd=root,text=True).strip()
    if Path(top).resolve()!=root: raise RuntimeError('Git checkout root mismatch: '+str(root))
    return subprocess.check_output(['git','rev-parse','HEAD'],cwd=root,text=True).strip()

def verify_sdk(root):
    if checked_git_head(root)!=DEFAULT_VST3_SDK_REVISION: raise RuntimeError('Unexpected VST3 SDK revision')
    found=[]
    for name,expected in SDK_SUBMODULES.items():
        actual=checked_git_head(root/name)
        if actual!=expected: raise RuntimeError('SDK submodule revision mismatch: '+name)
        found.append(name+' '+actual)
    if not (root/'pluginterfaces'/'vst'/'ivstaudioprocessor.h').is_file():
        raise RuntimeError('VST3 SDK headers missing')
    return '; '.join(found)

def sdk_placeholder(sdk, framework):
    """Return the bytes of the original tracked README, or None for an empty path.

    Never accept an arbitrary pre-existing SDK as the upstream placeholder.
    Git may materialize the tracked text with CRLF on Windows.
    """
    if sdk.is_symlink():
        raise RuntimeError('Refusing symlink SDK directory: '+str(sdk))
    if not sdk.exists():
        return None
    if not sdk.is_dir():
        raise RuntimeError('SDK path is not a directory: '+str(sdk))
    entries=list(sdk.iterdir())
    if not entries:
        return None
    if len(entries)==1 and entries[0].name=='README.md' and entries[0].is_file() and not entries[0].is_symlink():
        relative=(sdk/'README.md').relative_to(framework).as_posix()
        try:
            original=subprocess.check_output(['git','show','HEAD:'+relative],cwd=framework,stderr=subprocess.DEVNULL)
        except subprocess.CalledProcessError:
            pass
        else:
            data=entries[0].read_bytes()
            if data.replace(b'\r\n',b'\n')==original.replace(b'\r\n',b'\n'):
                return data
    raise RuntimeError('Unverified SDK directory exists; move it aside within this build folder and rerun: '+str(sdk))


def prepare_sdk(framework):
    sdk=framework/'Dependencies'/'IPlug'/'VST3_SDK'
    if sdk.is_symlink():
        raise RuntimeError('Refusing symlink SDK directory: '+str(sdk))
    if not (sdk/'.git').exists():
        # iPlug2 ships this directory with a tracked README placeholder.
        # Build the complete pinned checkout separately so a failed fetch
        # cannot destroy the placeholder or leave a half-initialized SDK.
        original=sdk_placeholder(sdk,framework)
        sdk.parent.mkdir(parents=True,exist_ok=True)
        if original is not None:
            note('Recognized original iPlug2 VST3 SDK README placeholder')
        with tempfile.TemporaryDirectory(prefix='VST3_SDK.fetch-',dir=sdk.parent) as temp:
            staged=Path(temp)/'checkout'
            staged.mkdir()
            run('git','init',cwd=staged)
            run('git','remote','add','origin','https://github.com/steinbergmedia/vst3sdk.git',cwd=staged)
            run('git','fetch','--depth','1','origin',DEFAULT_VST3_SDK_REVISION,cwd=staged)
            run('git','checkout','--detach','FETCH_HEAD',cwd=staged)
            if checked_git_head(staged)!=DEFAULT_VST3_SDK_REVISION:
                raise RuntimeError('Unexpected fetched VST3 SDK revision')
            run('git','submodule','update','--init','--depth','1','--',*SDK_SUBMODULES,cwd=staged)
            verify_sdk(staged)
            # Rename the original directory aside only after verification.
            # If installing the staged checkout fails, restore it verbatim.
            if sdk_placeholder(sdk,framework)!=original:
                raise RuntimeError('SDK placeholder changed while fetching')
            backup=Path(temp)/'original'
            had_directory=sdk.exists()
            if had_directory:
                sdk.rename(backup)
            try:
                staged.rename(sdk)
                verify_sdk(sdk)
            except BaseException:
                if not staged.exists() and sdk.exists():
                    sdk.rename(staged)
                if had_directory:
                    backup.rename(sdk)
                raise
    # Reuse only the exact pinned independent checkout. Reject mismatched
    # initialized submodules rather than silently rewriting their revisions.
    sdk_commit=checked_git_head(sdk)
    if sdk_commit!=DEFAULT_VST3_SDK_REVISION:
        raise RuntimeError('VST3 SDK revision mismatch: '+sdk_commit+' != '+DEFAULT_VST3_SDK_REVISION)
    missing=[]
    for name,expected in SDK_SUBMODULES.items():
        if not (sdk/name/'.git').exists():
            missing.append(name)
        elif checked_git_head(sdk/name)!=expected:
            raise RuntimeError('SDK submodule revision mismatch: '+name)
    if missing:
        run('git','submodule','update','--init','--depth','1','--',*missing,cwd=sdk)
    sdk_submodules=verify_sdk(sdk)
    return sdk_commit,sdk_submodules

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--revision', help='Override the known-good iPlug2 commit (existing checkout must match)')
    parser.add_argument('--check-source', action='store_true', help='Check full authored-source inventory without compiling or downloading')
    parser.add_argument('--review-only', action='store_true', help='Compile recent DSP suites from cumulative update; not a release build')
    parser.add_argument('--dsp-only', action='store_true', help='Run standalone C++ DSP tests without downloading anything')
    parser.add_argument('--no-install', action='store_true', help='Build and validate without installing')
    parser.add_argument('--generator', help='Override CMake generator')
    args=parser.parse_args()
    if args.check_source:
        check_source(); return
    if not shutil.which('cmake'): raise RuntimeError('Install CMake and a native C++ compiler first.')
    win=platform.system()=='Windows'
    gen=args.generator or ('Visual Studio 17 2022' if win else 'Ninja')
    flags=['-G',gen]
    if win and gen.startswith('Visual Studio'): flags+=['-A','x64']
    if args.review_only:
        if args.dsp_only or args.revision: parser.error('--review-only cannot be combined with --dsp-only or --revision')
        tests=ROOT/'build-review'
        run('cmake','-S',ROOT/'Tests'/'Review','-B',tests,*flags,'-DCMAKE_BUILD_TYPE=Release')
        run('cmake','--build',tests,'--config','Release','--parallel','2')
        run('ctest','--test-dir',tests,'-C','Release','--output-on-failure')
        note('PASS RECENT DSP REVIEW ONLY - not a native or full source build'); return
    check_source()
    run(sys.executable,ROOT/'Tools'/'EMBED_DUCK.py')
    run(sys.executable,ROOT/'Tools'/'EMBED_BATH_ART.py')
    run(sys.executable,ROOT/'Tests'/'test_packaging.py')
    run(sys.executable,ROOT/'Tests'/'test_mouse_adapter.py')
    note('STAGE 1/5: Configure and compile standalone tests')
    tests=ROOT/'build-dsp'
    run('cmake','-S',ROOT,'-B',tests,*flags,'-DCMAKE_BUILD_TYPE=Release','-DMB4_PLUGIN=OFF')
    run('cmake','--build',tests,'--config','Release')
    note('STAGE 2/5: Run every standalone test (verbose output)')
    run('ctest','--test-dir',tests,'-C','Release','--verbose','--output-on-failure')
    if args.dsp_only:
        note('PASS MB4 STANDALONE TESTS'); return
    note('STAGE 3/5: Prepare iPlug2 and VST3 SDK')
    framework=ROOT/'deps'/'iPlug2'
    note('Independent dependency directory: '+str(framework))
    requested_revision=args.revision or DEFAULT_IPLUG2_REVISION
    if not framework.exists():
        framework.parent.mkdir(exist_ok=True)
        run('git','clone','--progress','--no-checkout','https://github.com/iPlug2/iPlug2.git',framework)
        run('git','checkout','--detach',requested_revision,cwd=framework)
        run('git','submodule','update','--init','--recursive',cwd=framework)
    # Never silently change a previously built dependency checkout.
    actual_commit=checked_git_head(framework)
    expected_commit=subprocess.check_output(['git','rev-parse','--verify',requested_revision+'^{commit}'],cwd=framework,text=True).strip()
    if actual_commit!=expected_commit:
        raise RuntimeError('Dedicated iPlug2 checkout differs from requested revision: '+actual_commit+' != '+expected_commit)
    note('iPlug2 commit: '+actual_commit)
    if not (framework/'iPlug2.cmake').is_file(): raise RuntimeError('Current CMake-enabled iPlug2 checkout required.')
    sdk_commit,sdk_submodules=prepare_sdk(framework)
    note('VST3 SDK commit: '+sdk_commit)
    note('VST3 SDK submodules: '+sdk_submodules)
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
    (build/'RUBBER_DUCK_BUILD_RECEIPT.txt').write_text('iPlug2 commit: '+commit+'\nVST3 SDK commit: '+sdk_commit+'\nVST3 SDK submodules: '+sdk_submodules+'\nPlatform: '+platform.platform()+'\nBundle: '+str(output)+'\nSHA256: '+hashlib.sha256(binary.read_bytes()).hexdigest()+'\nNative smoke: PASS\n',encoding='utf-8')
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
        version_source=ROOT/'config.h'
        version=re.search(r'PLUG_VERSION_STR\s+"([^"]+)"',version_source.read_text(encoding='utf-8')) if version_source.is_file() else None
        note('Rubber Duck '+(version.group(1) if version else 'unknown version')+' build / '+platform.platform())
        try: main()
        except Exception as exc:
            note(traceback.format_exc());note('BUILD STOP: '+str(exc)); note('Build log: '+str(ROOT/'BUILD_LOG.txt'));sys.exit(1)
