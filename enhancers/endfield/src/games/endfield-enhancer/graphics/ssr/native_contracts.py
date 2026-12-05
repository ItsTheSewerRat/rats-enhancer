"""Generate local SSR instruction contracts from an explicitly reviewed Unity binary.

Offline only. Runtime resolution uses masked instructions, not these historical
RVAs or a file hash. Requires capstone; generated files are reviewed changes.
"""
import argparse, hashlib, json, pathlib, re, struct
from capstone import Cs, CS_ARCH_X86, CS_MODE_64, CS_GRP_JUMP, CS_GRP_CALL
from capstone.x86 import X86_OP_MEM, X86_REG_RIP, X86_OP_IMM

# Reviewed UnityPlayer.dll SHA256: 8cb5c3b5714e4dd61c2d4bd10024b506e9273bcf4b15c29df3a5dea0050ec9cc
# RVAs are offline evidence only. Runtime uses unique masked instructions.
TARGETS = [
 ('RenderSsr',0x24caa0,40,0xb0), ('ResetSsr',0x1f0db0,48,0xe2),
 ('ResetHistory',0x1f1790,20,25), ('RenderFullInput',0x24de7c,32,33),
 ('RenderLowInput',0x1851bf5,32,38), ('RenderFullQuality',0x24df6b,32,64),
 ('RenderLowQuality',0x1851ced,32,40), ('RenderOutput',0xf53fb3,32,48),
 ('BuildPyramid',0x40f220,64,124), ('RegisterFull',0xea8ea0,48,195),
 ('RegisterLow',0xea9130,48,77), ('AddRead',0x3d0ad0,111,115),
 ('PyramidSource',0x40f45e,48,57), ('FullDepthInput',0xeac211,180,304),
 ('LowDepthInput',0xeacee1,180,304),
]

def generate(path):
    data = path.read_bytes()
    pe = struct.unpack_from('<I', data, 60)[0]
    base = struct.unpack_from('<Q', data, pe + 48)[0]
    sections=[]
    for i in range(struct.unpack_from('<H', data, pe+6)[0]):
        off=pe+24+struct.unpack_from('<H',data,pe+20)[0]+40*i
        size,va,raw_size,raw=struct.unpack_from('<4I',data,off+8)
        flags=struct.unpack_from('<I',data,off+36)[0]
        sections.append((va,raw_size,raw,flags))
    def at(rva):
        for va,size,raw,_ in sections:
            if va<=rva<va+size:return raw+rva-va
        raise ValueError(hex(rva))
    decoder=Cs(CS_ARCH_X86,CS_MODE_64);decoder.detail=True
    if hashlib.sha256(data).hexdigest() != '8cb5c3b5714e4dd61c2d4bd10024b506e9273bcf4b15c29df3a5dea0050ec9cc': raise ValueError('Unreviewed UnityPlayer build')
    records=[]
    for name,rva,minimum,maximum in TARGETS:
        for length in range(minimum,maximum+1):
            code=bytearray();mask=bytearray()
            for ins in decoder.disasm(data[at(rva):at(rva)+maximum],base+rva):
                start=len(code);code.extend(ins.bytes);mask.extend(b'\xff'*ins.size)
                # RegisterLow is a duplicated wrapper: retain its reviewed callback displacement.
                # Address-dependent operands otherwise vary when functions move. Preserve
                # field displacements, register choices and ordinary immediates.
                if name != "RegisterLow" and any(op.type==X86_OP_MEM and op.mem.base==X86_REG_RIP for op in ins.operands):
                    mask[start+ins.disp_offset:start+ins.disp_offset+ins.disp_size]=b'\0'*ins.disp_size
                if ins.group(CS_GRP_JUMP) or ins.group(CS_GRP_CALL):
                    if ins.imm_size:mask[start+ins.imm_offset:start+ins.imm_offset+ins.imm_size]=b'\0'*ins.imm_size
                if ins.imm_size==8 and any(op.type==X86_OP_IMM and base<=op.imm<base+0x80000000 for op in ins.operands):
                    mask[start+ins.imm_offset:start+ins.imm_offset+8]=b'\0'*8
                if len(code)>=length:break
            if len(code)<length:raise ValueError('Incomplete decode: '+name)
            regex=re.compile(b''.join(re.escape(bytes([b])) if m else b'.' for b,m in zip(code,mask)),re.S)
            matches=[]
            for va,size,raw,flags in sections:
                if flags&0x20000000:matches.extend(va+m.start() for m in regex.finditer(data[raw:raw+size]))
            if matches==[rva]:break
        else:raise ValueError('Non-unique contract: '+name)
        records.append((name,code.hex(),mask.hex()))
        print(name,len(code),'unique')
    return records

def main():
    ap=argparse.ArgumentParser();ap.add_argument('unity',type=pathlib.Path);ap.add_argument('--reviewed-sha256',required=True);ap.add_argument('--check',action='store_true');args=ap.parse_args()
    if hashlib.sha256(args.unity.read_bytes()).hexdigest()!=args.reviewed_sha256.lower():raise ValueError('Source identity differs from the reviewed binary')
    rows=generate(args.unity)
    out='#pragma once\n// Generated offline by native_contracts.py. No runtime RVAs or file fingerprints.\n#include "../../core/native_resolver.hpp"\nnamespace endfield::ssr_native {\n'
    for name,code,mask in rows:
        out+=f'inline constexpr auto k{name} = native_resolver::Pattern("{code}", "{mask}");\n'
    out+='}\n'
    path=pathlib.Path(__file__).with_name('native_contracts.generated.hpp')
    if args.check:
        if path.read_text()!=out:raise ValueError('Generated contracts differ')
    else:path.write_text(out)
if __name__=='__main__':main()
