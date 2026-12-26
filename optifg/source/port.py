"""Reproduce the included x64 FrameGenNG mod from the exact uploaded 1.07 DLL.
Only reads an offline mod file. Requires Python 3, pefile, ziglang 0.13.0 and GNU binutils for x86-64.
Usage: python port.py original/FrameGenNG-main/payload/Bin64/dxgi.dll result.dll
"""
from hashlib import sha256
from pathlib import Path
import tempfile, subprocess, struct, sys
import pefile
def u32(x): return struct.pack('<I',x)
def u64(x): return struct.pack('<Q',x)
def wide(s): return s.encode('utf-16le')
def build(src):
    if sha256(src).hexdigest()!='ffe960e404546ed28f6b846c6fe1e4c1ec5cdbacb15ffd0abde4b1b309c368d1':
        raise ValueError('Expected the original FrameGenNG 1.07 payload at 51900f2d')
    pe=pefile.PE(data=src,fast_load=True)
    data=bytearray(src)
    def put(rva,buf):
        off=pe.get_offset_from_rva(rva)
        assert data[off:off+len(buf)]==src[off:off+len(buf)]
        data[off:off+len(buf)]=buf
    def asm(start,end,body):
        with tempfile.TemporaryDirectory() as work:
            subprocess.run(['as','--64','-o','part.o'],input=('.intel_syntax noprefix\n.text\n'+body+'\n').encode(),cwd=work,check=True)
            subprocess.run(['ld','--defsym=legacySkip=0x193328f','--defsym=moduleA=0x421a18','--defsym=proc=0x4219d8','--defsym=waitOne=0x421c10','--defsym=request=0x193c259','-m','elf_x86_64','-Ttext',hex(start),'-e',hex(start),'--oformat','binary','-o','part','part.o'],cwd=work,check=True)
            buf=(Path(work)/'part').read_bytes()
            assert 0<len(buf)<=end-start,(hex(start),len(buf))
            put(start,buf.ljust(end-start,b'\x90'))
    put(0x186b8c0,wide('OptiScaler.ini'))
    put(0x1815550,b'optifg31.json')
    # Use the wide CRT counterpart in the same import library, once, in BeamNGSettingsPath.
    # Reuse the old ASCII environment string slot and the end of the retired temp name.
    put(0x1815540,b'\0\0_wdupenv_s\0')
    put(0x18f9c50,u64(0x1815540))
    put(0x421d90,u64(0x1815540))
    put(0x16e6af4,wide('LOCALAPPDATA\0'))
    put(0xa5824,u32(0x16e6af4-0xa5828))
    asm(0xa58c1,0xa58f3,'''
        mov r8, [rbp+0x198]
        dec r8
        mov rdx, rdi
        xorps xmm0,xmm0
        movups [rsp+0x40],xmm0
        movups [rsp+0x50],xmm0
        lea rcx,[rsp+0x40]
        call 0x39860
    ''')
    # Use the same default user folder as the installer, even with a launcher INI.
    asm(0xa5aca,0xa5ad0,'jmp 0xa5ba9')
    # Prepare the Upscaler -> FSRFG swapchain. Startup never arms interpolation.
    asm(0xa8583,0xa85ec,'mov esi,1\nmov edi,1\njmp 0xa85ec')
    asm(0xa870f,0xa8723,'xor edx,edx')
    asm(0xa78ba,0xa78cf,'mov eax,2\nadd rsp,0x20\npop rbx\nret')
    # Setup never consumes a stale request or does filesystem work.
    asm(0xa84da,0xa8552,'''
        xor ebx,ebx
        mov BYTE PTR [rbp-8],0
        mov DWORD PTR [rbp-0x3c],2
        jmp 0xa8583
    ''')
    asm(0xa8776,0xa8781,'jmp 0xa88d9')
    # No optional runtime override file. Pair the skip with its destructor skip.
    asm(0xa6c89,0xa6c90,'jmp 0xa701d')
    asm(0xa7109,0xa7111,'jmp 0xa7175')
    asm(0xa6c3a,0xa6c3d,'mov r14d,edx')
    # The signal and control JSON share one nonrecursive settings directory.
    put(0x16e6b20,wide('optifg31.exit\0'))
    # Both filesystem builders use this private subdirectory of settings.
    # The storage is part of an obsolete runtime diagnostic string.
    put(0x18155c0,b'settings\\optifg31\0')
    put(0xa598a,u32(0x18155c0-0xa598e))
    put(0xa599c,u32(17))
    # This helper starts two parents above the JSON (already at settings).
    put(0xa60cc,u32(0x18155c9-0xa60d0))
    asm(0xa60d5,0xa60de,'mov QWORD PTR [rsp+0x38],8')
    # The optional diagnostic trace is disabled, including shutdown writes.
    put(0xa7a30,b'\xc3')
    # Start once during DX12 swapchain setup, never on Present. The original
    # watcher trampoline now invokes mode 2 (worker only) with its normal ABI.
    asm(0xb1472,0xb14d5,'mov cl,2\ncall 0xa7fb0\njmp 0xb14d5')
    # The last remaining callers set CL=1 at setup or CL=2 on the worker.
    asm(0xae511,0xae516,'nop')
    asm(0x2559d3,0x2559d8,'nop')
    asm(0xa7fe2,0xa7ff1,'''
        cmp cl,2
        .byte 0x74,0x59
        xor r9d,r9d
        lea r8,[rbp-0x30]
        xor edx,edx
    ''')
    asm(0xa800c,0xa8010,'cmp DWORD PTR [rbp-0x30],0')
    asm(0xa803b,0xa8040,'jmp 0xa847c')
    # Worker uses the existing function frame. Wait for writes, renames or
    # removal. Arm the next notification *before* reading, so changes during
    # a read cannot be lost. There is no timer, retry loop or per-frame open.
    from link_cef import link
    mod=link(pe,data)
    asm(0xa8040,0xa82e0,f'''
        lea rcx,[rip+kernel]
        call QWORD PTR [rip+moduleA]
        test rax,rax
        jz finish
        mov rbx,rax
        mov rcx,rbx
        lea rdx,[rip+first]
        call QWORD PTR [rip+proc]
        mov r12,rax
        test rax,rax
        jz finish
        mov rcx,rbx
        lea rdx,[rip+next]
        call QWORD PTR [rip+proc]
        mov r13,rax
        test rax,rax
        jz finish
        mov rcx,rbx
        lea rdx,[rip+close]
        call QWORD PTR [rip+proc]
        mov r14,rax
        test rax,rax
        jz finish
        lea rcx,[rsp+0x50]
        call 0xa5ff0
        lea rcx,[rsp+0x50]
        cmp QWORD PTR [rsp+0x68],7
        cmova rcx,[rsp+0x50]
        call {mod['BeamMeterFolder']}
        lea rcx,[rsp+0x50]
        cmp QWORD PTR [rsp+0x68],7
        cmova rcx,[rsp+0x50]
        xor edx,edx
        mov r8d,0x19
        call r12
        mov r15,rax
        lea rcx,[rsp+0x50]
        call 0x10720
        cmp r15,-1
        je finish
        test r15,r15
        jz finish
    read_request:
        call 0xa7d00
        test al,al
        jnz cleanup
        lea rcx,[rbp-0x20]
        call 0xa6200
        xor esi,esi
        cmp BYTE PTR [rbp+0x18],0
        je publish
        cmp DWORD PTR [rbp-0x1c],2
        jne release
        cmp QWORD PTR [rbp-8],4
        jne release
        lea rcx,[rbp-0x18]
        cmp QWORD PTR [rbp],15
        cmova rcx,[rbp-0x18]
        cmp DWORD PTR [rcx],0x33727366
        jne release
        cmp BYTE PTR [rbp-0x20],1
        sete sil
    release:
        lea rcx,[rbp-0x18]
        call 0x10450
    publish:
        mov BYTE PTR [rip+request],sil
        mov ecx,esi
        call {mod['BeamCounter']}
    wait_change:
        mov rcx,r15
        mov edx,-1
        call QWORD PTR [rip+waitOne]
        test eax,eax
        jne cleanup
        mov rcx,r15
        call r13
        test eax,eax
        jnz read_request
    cleanup:
        mov rcx,r15
        call r14
    finish:
        mov BYTE PTR [rip+request],0
        jmp 0xa847c
    kernel: .asciz "kernel32.dll"
    first: .asciz "FindFirstChangeNotificationW"
    next: .asciz "FindNextChangeNotification"
    close: .asciz "FindCloseChangeNotification"
    ''')
    # Skip optional GPU timing readbacks and the overlay timing queue.
    # R14 has been initialized to the current FG feature at this point.
    asm(0xae6f7,0xae700,'jmp 0xae929')
    # Replace the original shutdown comparison with an in-memory leaf that
    # ends with the same comparison. R15=State, R13=initialized Config. The
    # old hasPolled byte is now a single-writer atomic boolean on x86-64.
    asm(0xae54a,0xae552,'call 0xa82e0')
    asm(0xa82e0,0xa847c,'''
        xor eax,eax
        cmp DWORD PTR [r15+0x9c],1
        jne apply
        mov al,BYTE PTR [rip+request]
    apply:
        cmp BYTE PTR [r13+0x1a26],al
        je done
        mov BYTE PTR [r13+0x1a26],al
        mov BYTE PTR [r15+0x3fa],1
    done:
        cmp BYTE PTR [r15+0x9fc],0
        ret
    ''')
    # No XeFG / Streamline loaders, no XeFG input hook or automatic XeLL loader.
    for address in (0xa4330,0x432b0):
        asm(address,address+5,'xor eax,eax\nret')
    asm(0x333120,0x33317d,'jmp 0x33317d')
    # DX12 hooks are necessary for HUD tracking even with OverlayMenu disabled.
    put(0x32cf64,b'\x90'*6)
    # No Vulkan presentation hooks.
    put(0x257980,b'\xc3')
    # Select the actual provider by version instead of assuming a fixed FFX index.
    # The first config lookup has initialized RCX. Preserve nonvolatile registers.
    # Keep the existing AMD context create path, including the backend descriptor.
    asm(0x62bec,0x62ce7,'''
        mov rbx,rcx
        call 0x2ccb0
        mov r8,[rax+0x7c0]
        mov r9,[rax+0x7c8]
        mov r10,[rax+0x7d8]
        mov r11,[rax+0x7e0]
        xor edx,edx
    scan:
        cmp r8,r9
        jae missing
        cmp r10,r11
        jae missing
        mov rcx,[r8]
        test rcx,rcx
        jz next
    token:
        mov al,[rcx]
        test al,al
        jz next
        cmp al,48
        jb advance
        cmp al,57
        ja advance
        cmp al,51
        jne next
        cmp BYTE PTR [rcx+1],46
        jne next
        cmp BYTE PTR [rcx+2],49
        jne next
        cmp BYTE PTR [rcx+3],46
        jne next
        movzx eax,BYTE PTR [rcx+4]
        sub eax,48
        cmp eax,9
        jbe found
    advance:
        inc rcx
        jmp token
    next:
        add r8,8
        add r10,8
        inc edx
        jmp scan
    found:
        mov [rbx+0x14ec],edx
        mov BYTE PTR [rbx+0x14f0],1
        jmp 0x62ce7
    missing:
        mov BYTE PTR [rbx+0x1a26],0
        mov BYTE PTR [rbx+0x1a27],1
        jmp 0x62fbd
    ''')
    asm(0x62d6c,0x62d72,'jmp 0x62d72')
    # Native FFX API and legacy FSR 3. Preserve dispatch result in EBX, as before.
    # R8 is the exact dispatch descriptor, RDX selects its layout. Both calls still
    # enter the existing UpscaleEnd prologue, which saves RBX at final RSP+118h.
    asm(0x245d1c,0x245d27,'''
        mov r8,rbx
        mov ebx,eax
        mov rcx,rdi
        xor edx,edx
    ''')
    asm(0x24ce16,0x24ce28,'''
        mov r8,rbx
        mov ebx,eax
        mov BYTE PTR [rip+legacySkip],0
        mov rcx,rdi
        or edx,-1
    ''')
    # HookToCommandList success, before releasing the temporary list.
    asm(0x83cc2,0x83ce1,f'''
        mov rcx,[rbp+0x27]
        call {mod['BeamInstall']}
        jmp 0x83da8
    ''')
    asm(0x1d2191,0x1d2196,f"call {mod['BeamResetState']}")
    # Arm only on a successful native FSR dispatch. Do not copy upscaler color.
    asm(0x1d2276,0x1d24ff,f'''
        test cl,cl
        jz done
        cmp DWORD PTR [rsp+0x118],0
        jne done
        test rdi,rdi
        jz arm
        mov eax,-1
        cmp rdi,rax
        jne done
    arm:
        mov rcx,rbx
        call {mod['BeamArm']}
    done:
        jmp 0x1d24ff
    ''')
    # Locked resource map. Validate the final copy and retain both native
    # readiness and FFX state checks. No stale tag when either check fails.
    asm(0x5d33c,0x5d409,f'''
        mov rbx,[rbp-0x10]
        mov rcx,rbx
        call {mod['BeamConsume']}
        test al,al
        jz 0x5d46b
        mov rax,[rdi]
        movsxd rcx,DWORD PTR [rax+4]
        add rcx,rdi
        mov r8d,r14d
        mov edx,2
        call 0x72f40
        test al,al
        jz 0x5d46b
        jmp 0x5d409
    ''')
    # Register exactly one composition path, keyed by FFX frame ID.
    asm(0x5d7f7,0x5d7fc,f"call {mod['BeamConfigure']}")
    # Reuse the stock Color copy, never the reprojection or mouse code.
    asm(0x5fb8d,0x5fba3,f"""
        mov rcx,r13
        mov rdx,r14
        call {mod['BeamNeed']}
        test al,al
        jz 0x600ce
    """)
    # Keep normal generation if the extra Color allocation fails.
    asm(0x5fcba,0x5fcce,"test al,al\njz 0x600c3\njmp 0x5fd7e")
    # Skip formatting and naming the cached Color texture on the hot path.
    asm(0x5fd7e,0x5fd89,"jmp 0x5fec3")
    asm(0x5fef1,0x5ff7d,f"""
        mov rcx,r13
        mov rdx,r14
        mov r8,rbx
        call {mod['BeamRestore']}
        jmp 0x600c3
    """)
    # Avoid repair on a validated clean scene.
    asm(0x61453,0x6146c,'jmp 0x61970')
    out=pefile.PE(data=bytes(data),fast_load=True)
    out.OPTIONAL_HEADER.CheckSum=out.generate_checksum()
    return out.write()
if __name__=='__main__':
    src,dst=map(Path,sys.argv[1:])
    if dst.exists(): raise FileExistsError(dst)
    buf=build(src.read_bytes())
    dst.write_bytes(buf)
    print(sha256(buf).hexdigest(),dst)
