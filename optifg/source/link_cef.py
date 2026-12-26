"""Static AMD64 COFF link step for the pinned, unsigned mod. No game files involved."""
from pathlib import Path
import struct,subprocess,sys,tempfile
from struct import unpack_from as get,pack_into as put
def align(x,n):return (x+n-1)&-n
def compile_module():
    src=Path(__file__).parent.resolve()/'tree/FrameGenNGEngine/hooks/BeamCef.cpp'
    with tempfile.TemporaryDirectory() as work:
        obj=Path(work)/'BeamCef.obj'
        subprocess.run([sys.executable,'-m','ziglang','c++','-target','x86_64-windows-gnu','-O2','-DBEAM_PORT',
            '-ffreestanding','-fno-stack-protector','-fno-exceptions','-fno-rtti','-funwind-tables','-g0',
            '-std=c++17','-nostdlib++','-fno-ident','-c',str(src),'-o',str(obj)],check=True)
        return obj.read_bytes()
def link(pe,data):
    obj=compile_module()
    cpu,count,_,syms,num,opth,_=get('<HHIIIHH',obj)
    assert cpu==0x8664 and opth==0
    # Export-free internal functions of this exact FrameGenNG revision.
    ext={'BeamState':0x2ccb0,'DetourAttach':0x3f2470,'DetourTransactionBegin':0x3f2ec0,
         'DetourTransactionCommit':0x3f2f30,'DetourUpdateThread':0x3f33e0}
    ext['BeamOriginalConfigure']=0x58530
    pe.parse_data_directories(directories=[1])
    for m in pe.DIRECTORY_ENTRY_IMPORT:
        for i in m.imports:
            if i.name:ext["__imp_"+i.name.decode()]=i.address-pe.OPTIONAL_HEADER.ImageBase
    rx=pe.OPTIONAL_HEADER.SizeOfImage
    rw=rx+0x40000
    ed=pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
    assert ed.Size%12==0
    code=bytearray()
    # Force any aggregate zero/copy operations through the original CRT IAT.
    for name in ['memset','memcpy']:
        ext[name]=rx+len(code)
        code+=b'\xff\x25'+struct.pack('<i',ext['__imp_'+name]-ext[name]-6)
    bss=0
    sections={}
    for i in range(1,count+1):
        name,_,_,n,pos,rel,_,nr,_,flags=get('<8sIIIIIIHHI',obj,20+40*(i-1))
        name=name.rstrip(b'\0')
        if not n or flags&0x800: continue
        if name==b'.bss':
            sections[i]=(rw,0,0,n)
            bss=n
            bss_index=i
            continue
        assert name in (b'.text',b'.rdata',b'.pdata',b'.xdata'),name
        code+=bytes(-len(code)%16)
        if name==b'.pdata':
            pd=rx+len(code)
            code+=pe.get_data(ed.VirtualAddress,ed.Size)
            pdsize=ed.Size+n
        sections[i]=(rx+len(code),rel,nr,n)
        code+=obj[pos:pos+n]
    assert len(code)<rw-rx and bss
    rw=rx+align(len(code),pe.OPTIONAL_HEADER.SectionAlignment)
    sections[bss_index]=(rw,0,0,bss)
    addresses={}
    result={}
    i=0
    while i<num:
        name,value,section,_,_,extra=get('<8sIhHBB',obj,syms+18*i)
        if name[:4]==bytes(4):
            pos=syms+18*num+get('<I',name,4)[0]
            name=obj[pos:obj.index(b'\0',pos)]
        label=name.rstrip(b'\0').decode()
        if section in sections:addresses[i]=sections[section][0]+value
        if section==0:addresses[i]=ext[label]
        if label in ('BeamInstall','BeamArm','BeamConsume','BeamResetState','BeamConfigure','BeamNeed','BeamRestore','BeamCounter','BeamMeterFolder'):result[label]=addresses[i]
        i+=1+extra
    for start,rel,nr,n in sections.values():
        for i in range(nr):
            offset,index,kind=get('<IIH',obj,rel+10*i)
            assert offset+4<=n and kind in (3,4)
            rva=start+offset
            val=get('<i',code,rva-rx)[0]+addresses[index]
            if kind==4:val-=rva+4
            put('<i',code,rva-rx,val)
    entries=list(struct.iter_unpack('<III',code[pd-rx:pd-rx+pdsize]))
    assert all(a<b and b<=c for (a,b,_),(c,_,_) in zip(entries,entries[1:]))
    fh=pe.FILE_HEADER
    oh=pe.OPTIONAL_HEADER
    at=pe.sections[-1].get_file_offset()+40
    assert at+80<=pe.sections[0].PointerToRawData and not any(data[at:at+80])
    assert len(data)%oh.FileAlignment==0
    size=align(len(code),oh.FileAlignment)
    put('<8sIIIIIIHHI',data,at,b'.cef',len(code),rx,size,len(data),0,0,0,0,0x60000020)
    put('<8sIIIIIIHHI',data,at+40,b'.cefvar',bss,rw,0,0,0,0,0,0,0xc0000080)
    put('<H',data,fh.get_field_absolute_offset('NumberOfSections'),fh.NumberOfSections+2)
    for k,v in [('SizeOfImage',align(rw+bss,oh.SectionAlignment)),('SizeOfCode',oh.SizeOfCode+size),
                ('SizeOfUninitializedData',oh.SizeOfUninitializedData+bss)]:
        put('<I',data,oh.get_field_absolute_offset(k),v)
    put('<II',data,ed.get_file_offset(),pd,pdsize)
    data+=code.ljust(size,b'\0')
    print('CEF entries', {k:hex(v) for k,v in result.items()})
    return result
