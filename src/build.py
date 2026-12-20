"""Cross-build on Linux x86-64 with GCC, LLVM 19 and GNU binutils."""
from ctypes import CDLL, c_int as I, c_void_p as P, c_char_p as S, c_size_t as Z, byref, POINTER
from pathlib import Path
import re, subprocess, os
os.chdir(Path(__file__).resolve().parent.parent)
for d in ['mods','build']:Path(d).mkdir(exist_ok=True)
def run(*args):
    subprocess.run(args,check=True)
run('gcc','-mabi=ms','-S','-std=c11','-Os','-ffreestanding','-fno-asynchronous-unwind-tables','-fno-stack-protector','-fno-ident','-mno-red-zone','-fno-jump-tables','-fpie','-Wall','-Wextra','-Werror','src/flight.c','-o','build/flight.s')
llvm=CDLL('libLLVM.so.19.1')
def call(name,result,args,*params):
    f=getattr(llvm,'LLVM'+name)
    f.restype=result
    f.argtypes=args
    return f(*params)
for x in ('TargetInfo','Target','TargetMC','AsmParser','AsmPrinter'):
    call('InitializeX86'+x,None,[])
triple=b'x86_64-pc-windows-msvc'
err=S()
target=P()
if call('GetTargetFromTriple',I,[S,POINTER(P),POINTER(S)],triple,byref(target),byref(err)):raise RuntimeError(err.value)
tm=call('CreateTargetMachine',P,[P,S,S,S,I,I,I],target,triple,b'generic',b'',2,0,0)
def assemble(filename,asm):
    m=call('ModuleCreateWithName',P,[S],b'HeliInvertYAxis')
    call('SetTarget',None,[P,S],m,triple)
    asm=asm.encode()
    call('SetModuleInlineAsm2',None,[P,S,Z],m,asm,len(asm))
    if call('TargetMachineEmitToFile',I,[P,P,S,I,POINTER(S)],tm,m,filename.encode(),1,byref(err)):raise RuntimeError(err.value)
asm=''
for line in Path('build/flight.s').read_text().splitlines():
    op=line.strip().split()
    if not op or op[0] in ('.type','.size','.local','.file'):continue
    if op[0]=='.section':
        if op[1].startswith('.note'):continue
        assert op[1].startswith(('.rodata','.data.rel.ro'))
        line='.section .rdata,"dr"'
    if op[0]=='.comm':
        name,size,align=op[1].split(',')
        line=f'.bss\n.balign {align}\n{name}:\n.zero {size}\n.text'
    asm+=line.replace('@PLT','').replace('.string\t','.asciz\t').replace('.value\t','.short\t')+'\n'
assemble('build/flight.obj',asm)
# Generate only the import library for the Windows APIs used by this mod.
apis="GetModuleHandleA VirtualQuery VirtualProtect GetModuleFileNameW CreateFileW WriteFile CloseHandle ReadProcessMemory CreateThread Sleep GetStdHandle GetLocalTime".split()
assemble('build/import.obj','.text\n'+''.join(f'.globl {x}\n{x}: ret\n' for x in apis))
Path('build/import.def').write_text('LIBRARY KERNEL32.dll\nEXPORTS\n'+'\n'.join(apis)+'\n')
ld=['ld','-mi386pep','-shared','--no-insert-timestamp','--entry','0']
run(*ld,'--out-implib','build/kernel32.a','-o','build/import.tmp','build/import.obj','build/import.def')
run(*ld[:-1],'DllMain','--exclude-all-symbols','--dynamicbase','--nxcompat','--high-entropy-va','--enable-reloc-section','--strip-all','--image-base','0x180000000','-o','mods/HeliInvertYAxis.dll','build/flight.obj','build/kernel32.a')
