"""The programs for the first part of the radio's video chip (a small MIPS processor) that carplay.c's chip test uses, see chipvideo.c and chiptest.h. GPL-3.0.
make.py calls header(): only what is ours goes into the program of the stick, the rest is on the radio.  python chipprog.py out.h [radio's program.bin folder]: also whole images, for a test on the PC
Each one is the radio's own program with a few words changed and a piece added behind it (from A978) and behind its data (from 2A80):
  PROBE  reads blocks of 8 x 8 as the chip does it, and writes into the numbers what the bit hardware had before and after each of them (range, offset, bit position; after the first ones all 460 states, not before them: asking for them could disturb the block)
  SOFT_B blocks of 8 x 8 and the mark for them are decoded by the program, in the middle of the hardware's arithmetic decoding;  SOFT_A the blocks only
  ALONE  takes squares without numbers and puts numbers of its own into them: a test for the second part alone, whatever the bit hardware can do"""
import re, struct, sys
R = {n: i for i, n in enumerate("zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra".split())}
R3 = {"addu": 0x21, "subu": 0x23, "and": 0x24, "or": 0x25, "xor": 0x26, "sltu": 0x2B, "slt": 0x2A, "movz": 0x0A, "movn": 0x0B}; SH = {"sll": 0, "srl": 2, "sra": 3}; SV = {"sllv": 4, "srlv": 6}
IM = {"addiu": 9, "sltiu": 11, "slti": 10, "andi": 12, "ori": 13, "xori": 14}; ME = {"lb": 0x20, "lh": 0x21, "lbu": 0x24, "lhu": 0x25, "lw": 0x23, "sb": 0x28, "sh": 0x29, "sw": 0x2B}
def asm(text, base, sym):
    """a small assembler. put channel, register, bits: into the numbers (0); getbits: raw bits of the film; hw: a word as it is"""
    lab = dict(sym); L = []; pc = base
    for l in text.splitlines():
        l = l.split("#")[0].strip()
        while (m := re.match(r"(\w+):\s*", l)): assert m[1] not in lab, m[1]; lab[m[1]] = pc; l = l[m.end():]
        if l: L.append((pc, l)); pc += 4
    v = lambda x: eval(x, {}, lab); out = []
    for pc, l in L:
        op, _, a = l.partition(" "); a = [x.strip() for x in a.split(",")] if a.strip() else []; b = lambda t: (v(t) - pc - 4 >> 2) & 0xFFFF
        if op == "nop": w = 0
        elif op in R3: w = R[a[1]] << 21 | R[a[2]] << 16 | R[a[0]] << 11 | R3[op]
        elif op in SH: w = R[a[1]] << 16 | R[a[0]] << 11 | v(a[2]) << 6 | SH[op]
        elif op in SV: w = R[a[2]] << 21 | R[a[1]] << 16 | R[a[0]] << 11 | SV[op]
        elif op in IM: w = IM[op] << 26 | R[a[1]] << 21 | R[a[0]] << 16 | v(a[2]) & 0xFFFF
        elif op == "li": w = 9 << 26 | R[a[0]] << 16 | v(a[1]) & 0xFFFF
        elif op == "move": w = R[a[1]] << 21 | R[a[0]] << 11 | 0x21
        elif op in ME: m = re.match(r"(.*)\((\w+)\)$", a[1]); w = ME[op] << 26 | R[m[2]] << 21 | R[a[0]] << 16 | v(m[1] or "0") & 0xFFFF
        elif op in ("beq", "bne"): w = (4 if op == "beq" else 5) << 26 | R[a[0]] << 21 | R[a[1]] << 16 | b(a[2])
        elif op in ("beqz", "bnez"): w = (4 if op == "beqz" else 5) << 26 | R[a[0]] << 21 | b(a[1])
        elif op == "b": w = 4 << 26 | b(a[0])
        elif op == "bgez": w = 1 << 26 | R[a[0]] << 21 | 1 << 16 | b(a[1])
        elif op in ("j", "jal"): w = (2 if op == "j" else 3) << 26 | v(a[0]) >> 2 & 0x3FFFFFF
        elif op == "jr": w = R[a[0]] << 21 | 8
        elif op == "clz": w = 0x1C << 26 | R[a[1]] << 21 | R[a[0]] << 16 | R[a[0]] << 11 | 0x20
        elif op == "getbits": w = R[a[1]] << 21 | 1 << 16 | R[a[0]] << 11 | 0x38
        elif op == "put": w = R[a[1]] << 16 | v(a[0]) << 11 | v(a[2]) << 6 | 0x3B
        elif op == "hw": w = v(a[0])
        else: sys.exit("?? " + l)
        assert 0 <= w < 1 << 32, l; out.append(w)
    return out, lab
# the standard's tables: the ranges of the 64 states, the next state after the less likely bin, the places of "is it 0" and "is it the last" in a block of 8 x 8
def tables():
    n = """128 176 208 240 128 167 197 227 128 158 187 216 123 150 178 205 116 142 169 195 111 135 160 185 105 128 152 175 100 122 144 166 95 116 137 158 90 110 130 150 85 104 123 142 81 99 117 135 77 94 111 128 73 89 105 122 69 85 100 116 66 80 95 110
     62 76 90 104 59 72 86 99 56 69 81 94 53 65 77 89 51 62 73 85 48 59 69 80 46 56 66 76 43 53 63 72 41 50 59 69 39 48 56 65 37 45 54 62 35 43 51 59 33 41 48 56 32 39 46 53 30 37 43 50 29 35 41 48 27 33 39 45 26 31 37 43 24 30 35 41 23 28 33 39 22 27 32 37
     21 26 30 35 20 24 29 33 19 23 27 31 18 22 26 30 17 21 25 28 16 20 23 27 15 19 22 25 14 18 21 24 14 17 20 23 13 16 19 22 12 15 18 21 12 14 17 20 11 14 16 19 11 13 15 18 10 12 15 17 10 12 14 16 9 11 13 15 9 11 12 14 8 10 12 14 8 9 11 13 7 9 11 12
     7 9 10 12 7 8 10 11 6 8 9 11 6 7 9 10 6 7 8 9 2 2 2 2"""
    nl = [0, 0, 1, 2, 2, 4, 4, 5, 6, 7, 8, 9, 9, 11, 11, 12, 13, 13, 15, 15, 16, 16, 18, 18, 19, 19, 21, 21, 22, 22, 23, 24, 24, 25, 26, 26, 27, 27, 28, 29, 29, 30, 30, 30, 31, 32, 32, 33, 33, 33, 34, 34, 35, 35, 35, 36, 36, 36, 37, 37, 37, 38, 38, 63]
    s8 = [0, 1, 2, 3, 4, 5, 5, 4, 4, 3, 3, 4, 4, 4, 5, 5, 4, 4, 4, 4, 3, 3, 6, 7, 7, 7, 8, 9, 10, 9, 8, 7, 7, 6, 11, 12, 13, 11, 6, 7, 8, 9, 14, 10, 9, 8, 6, 11, 12, 13, 11, 6, 9, 14, 10, 9, 11, 12, 13, 11, 14, 10, 12]
    l8 = [0] + [1] * 15 + [2] * 16 + [3] * 8 + [4] * 8 + [5] * 4 + [6] * 4 + [7] * 4 + [8] * 3; n = [int(x) for x in n.split()]; assert len(n) == 256 and len(nl) == 64 and len(s8) == len(l8) == 63
    return bytes(n) + bytes((m ^ (p == 0)) << 6 | nl[p] for m in (0, 1) for p in range(64)) + bytes(s8) + b"\0" + bytes(l8) + b"\0"      # from 2A80; behind it 64 bytes that the program and the test use
SYM = dict(ST=0x28B0, LPS=0x2A80, NLT=0x2B80, S8T=0x2C00, L8T=0x2C40, T8T=0x2C80, FMT=0x2CBC, HEADS=0x2CBE, POS=0x2CC0, LV=0x2D00, CNT=0x28B0)
SYM.update(SIGA=SYM["ST"] + 458 - 402, LASTA=SYM["ST"] + 458 - 417, ABSA=SYM["ST"] + 458 - 426, T8A=SYM["ST"] + 458 - 399)
WAIT = """
wait: nop                   # until there is room for the numbers, as the radio's program does it before each block
 nop
 nop
 hw 0x34c
 nop
 nop
wa1: lhu v0,0x744a(zero)
 andi v0,v0,0x3f
 slti v0,v0,0x1c
 beqz v0,wa1
 nop
 nop
 nop
 nop
 nop
 hw 0x30c
 nop
 jr ra
 nop
heads: or v0,v0,a0          # what is written about a square: with the bits HEADS, if it has the mark
 lbu v1,0x38(a3)
 lhu a0,HEADS(zero)
 movz a0,zero,v1
 or v0,v0,a0
 j 0x8a1c
 nop
"""
# FMT: 0 = one block of 64, 1 = four of 16 that take turns (as the simple codes have it), 2 = as the MPEG films have it; + 4 = the level before the place, + 8 = how many zeros instead of the place
EMIT = """
emit: addiu sp,sp,-8        # s6 numbers, places at POS, levels at LV, t9 = FMT. Changes s1 s2 s3 s5 t1 t2 t7 t8 v0 v1 a0 a2 a3
 sw ra,4(sp)
 andi a0,t9,3
 beqz a0,em1
 move s1,zero               # which bits of the place say to which block a number belongs
 addiu a0,a0,-1
 bnez a0,mpeg
 li s1,3
em1: move s2,zero           # the block
em2: move s5,zero
 move t8,zero
em3: lbu a0,POS(s5)
 addiu s5,s5,1
 and a0,a0,s1
 xor a0,a0,s2
 sltiu a0,a0,1
 bne s5,s6,em3
 addu t8,t8,a0
 sltu a0,zero,t8
 put 0,a0,1                 # is there anything
 beqz t8,em9
 addiu t8,t8,-1
 beqz s1,em4
 li t7,-1
 b em5
 put 0,t8,4
em4: put 0,t8,6
em5: move s5,zero
em6: lbu s3,POS(s5)
 and a0,s3,s1
 bne a0,s2,em8
 andi a0,s5,15
 bnez a0,em7
 nop
 beqz s5,em7
 nop
 jal wait
 nop
em7: beqz s1,em10
 nop
 srl s3,s3,2
em10: andi a0,t9,8
 beqz a0,em11
 move a3,s3
 subu a3,s3,t7
 addiu a3,a3,-1
 move t7,s3
em11: andi a0,t9,4
 beqz a0,em12
 nop
 jal level
 nop
em12: beqz s1,em13
 nop
 b em14
 put 0,a3,4
em13: put 0,a3,6
em14: andi a0,t9,4
 bnez a0,em8
 nop
 jal level
 nop
em8: addiu s5,s5,1
 bne s5,s6,em6
 nop
em9: beqz s1,em15
 addiu s2,s2,1
 sltiu a0,s2,4
 bnez a0,em2
 nop
em15: lw ra,4(sp)
 jr ra
 addiu sp,sp,8
level: sll a2,s5,1
 lh v1,LV(a2)
 addiu v0,v1,0x7f
 sltiu v0,v0,0xfe
 bnez v0,lv1
 li a0,0x7f
 put 0,a0,8
 jr ra
 put 0,v1,13
lv1: jr ra
 put 0,v1,8
mpeg: move s5,zero
 li t7,-1
mp1: andi a0,s5,15
 bnez a0,mp2
 nop
 beqz s5,mp2
 nop
 jal wait
 nop
mp2: lbu s3,POS(s5)
 sll a2,s5,1
 lh v1,LV(a2)
 subu a3,s3,t7
 addiu a3,a3,-1
 move t7,s3
 addiu s5,s5,1
 xor t8,s5,s6
 sltiu t8,t8,1              # the last one
 put 0,a3,6
 addiu v0,v1,0x7f
 sltiu v0,v0,0xfe
 bnez v0,mp3
 li a0,0x7f
 put 0,a0,8
 put 0,t8,1
 b mp4
 put 0,v1,13
mp3: put 0,v1,8
 put 0,t8,1
mp4: bne s5,s6,mp1
 nop
 b em15
 nop
"""
SOFT = """
tramp: sb v0,ST(t1)         # a copy of each start state, place 459 - (t1 + 1)
 j 0x96cc
 nop
bin8: lbu v1,0(a3)          # one bin: t1 range, t2 offset, a3 its state. v0 = the bin
 srl a0,t1,6
 andi a0,a0,3
 andi a2,v1,63
 sll a2,a2,2
 addu a2,a2,a0
 lbu a2,LPS(a2)
 srl v0,v1,6
 subu t1,t1,a2
 sltu a0,t2,t1
 beqz a0,lps
 andi a0,v1,63
 sltiu a0,a0,62
 addu v1,v1,a0
 sltiu a0,t1,256
 bnez a0,ren
 sb v1,0(a3)
 jr ra
 nop
ren: sll t1,t1,1
 getbits a0,s4
 sll t2,t2,1
 jr ra
 or t2,t2,a0
lps: subu t2,t2,t1
 move t1,a2
 lbu a0,NLT(v1)
 clz a2,a2
 sb a0,0(a3)
 addiu a2,a2,-23
 sllv t1,t1,a2
 sllv t2,t2,a2
 getbits a0,a2
 or t2,t2,a0
 jr ra
 xori v0,v0,1
byp: getbits a0,s4          # a bin without a state. v0 = 1 for 0 (!)
 sll t2,t2,1
 or t2,t2,a0
 sltu v0,t2,t1
 bnez v0,byr
 nop
 subu t2,t2,t1
byr: jr ra
 nop
res8: addiu sp,sp,-40       # one block of 8 x 8. The radio's program has waited until the hardware is at rest
 sw ra,36(sp)
 sw s1,8(sp)
 sw s2,12(sp)
 sw s3,16(sp)
 sw s4,20(sp)
 sw s5,24(sp)
 sw s6,28(sp)
 li s4,1
 nop
 nop
 lhu t1,0x7508(zero)        # the hardware's range
 lhu t2,0x750c(zero)        # and offset
 move s5,zero
 move s6,zero
sig: lbu a0,S8T(s5)
 li a3,SIGA
 jal bin8
 subu a3,a3,a0
 beqz v0,nxt
 lbu a0,L8T(s5)
 sb s5,POS(s6)
 addiu s6,s6,1
 li a3,LASTA
 jal bin8
 subu a3,a3,a0
 bnez v0,lev
nxt: addiu s5,s5,1
 sltiu v0,s5,63
 bnez v0,sig
 nop
 sb s5,POS(s6)
 addiu s6,s6,1
lev: addiu s5,s6,-1         # from the last one down
 li s1,1                    # ones so far (0 = a larger one was there)
 move s2,zero               # larger ones, at most 4
le1: li a3,ABSA
 jal bin8
 subu a3,a3,s1
 li s3,1
 beqz v0,one1
 li a3,ABSA-5
 subu a3,a3,s2
pre: addiu s3,s3,1
 sltiu v0,s3,15
 beqz v0,esc
 nop
 jal bin8
 nop
 bnez v0,pre
 nop
big1: move s1,zero
 sltiu v0,s2,4
 b sgn
 addu s2,s2,v0
one1: beqz s1,sgn
 sltiu v0,s1,4
 addu s1,s1,v0
sgn: jal byp
 nop
 bnez v0,sto
 nop
 subu s3,zero,s3
sto: sll a0,s5,1
 sh s3,LV(a0)
 addiu s5,s5,-1
 bgez s5,le1
 nop
 sh t1,0x7508(zero)
 sh t2,0x750c(zero)
 nop
 nop
 andi a0,t0,0xc0            # the four small blocks of this one: "not empty", for the neighbours
 srl a0,a0,4
 sltiu v0,a0,12
 bnez v0,nz1
 nop
 addiu a0,a0,1              # registers 0 to 11, 13 to 16
nz1: addiu a2,a0,4
nz2: hw 0x3d|2<<6|4<<21|20<<16
 addiu a0,a0,1
 bne a0,a2,nz2
 nop
 lhu t9,FMT(zero)
 jal emit
 nop
 lw ra,36(sp)
 lw s1,8(sp)
 lw s2,12(sp)
 lw s3,16(sp)
 lw s4,20(sp)
 lw s5,24(sp)
 lw s6,28(sp)
 jr ra
 addiu sp,sp,40
esc: move a2,zero           # level 15 and more
es1: jal byp
 nop
 bnez v0,es2
 sllv a3,s4,a2
 addu s3,s3,a3
 addiu a2,a2,1
 sltiu v0,a2,16             # more cannot be: then what was read is not right, and this would not end
 bnez v0,es1
 nop
es2: beqz a2,big1
 addiu a2,a2,-1
 jal byp
 sllv a3,s4,a2
 bnez v0,es2
 nop
 b es2
 addu s3,s3,a3
"""
MARK = """
t8sw: addiu sp,sp,-16       # the mark of the square a0. T8T[x] = row + 1 of the last square with the mark in this column
 sw ra,12(sp)
 sw s4,8(sp)
 lhu t7,0(a0)
 lhu t8,2(a0)
 jal wait
 li s4,1
 addiu t9,t8,1
 li a3,T8A
 lbu v0,T8T(t7)
 bne v0,t8,t81
 nop
 beqz t8,t81
 nop
 addiu a3,a3,-1
t81: beqz t7,t82
 lbu v0,T8T-1(t7)
 bne v0,t9,t82
 nop
 addiu a3,a3,-1
t82: lhu t1,0x7508(zero)
 jal bin8
 lhu t2,0x750c(zero)
 beqz v0,t83
 nop
 sb t9,T8T(t7)
t83: sh t1,0x7508(zero)
 sh t2,0x750c(zero)
 lw ra,12(sp)
 lw s4,8(sp)
 jr ra
 addiu sp,sp,16
"""
PROBE = """
prb: addiu sp,sp,-16
 sw ra,12(sp)
 sw s4,8(sp)
 lhu a2,CNT(zero)           # blocks so far
 ori v0,t0,5
p1: jal log                 # before: 5A5A, count, range, offset, bit position
 nop
 ori v0,t0,5
 li v1,0x40
 nop
 hw 0x0043173c              # the hardware reads the block
 li a0,300                  # time to finish
p2: addiu a0,a0,-1
 bnez a0,p2
 nop
 jal log                    # and after
 nop
 lhu a2,CNT(zero)
 addiu a2,a2,1
 sh a2,CNT(zero)
 sltiu v0,a2,9              # the states again after each of the first 8 blocks
 beqz v0,p3
 nop
 jal ctx
 nop
p3: lw ra,12(sp)
 lw s4,8(sp)
 jr ra
 addiu sp,sp,16
log: li a0,0x5a5a
 put 0,a0,16
 lhu a0,CNT(zero)
 put 0,a0,16
 lhu a0,0x7508(zero)
 put 0,a0,16
 lhu a0,0x750c(zero)
 put 0,a0,16
 lhu a0,0x7424(zero)
 put 0,a0,16
 lhu a0,0x7426(zero)
 jr ra
 put 0,a0,16
ctx: move a2,zero
 li a0,0x3c3c
 put 0,a0,16
c1: sh a2,0x7500(zero)
 nop
 nop
 lhu a0,0x7504(zero)
 addiu a2,a2,1
 put 0,a0,8
 sltiu a0,a2,460
 bnez a0,c1
 nop
 jr ra
 nop
"""
# What ALONE puts into the squares (chipfilm5.py has the same as a film): n = number of the square, 50 in a row, parts 0 and 3 of the square.
#   rows 0 to 3: blocks of 4 x 4 (their size is known, the order inside is not): place then level, level then place, zeros then level, level then zeros
#   rows 4 to 9: blocks of 8 x 8 as FMT says (nothing with FMT + 16);  row 10: 4 x 4 once more in the order of FMT: is everything still in step?  the others: nothing
ALONE = """
alone: addiu sp,sp,-48      # a0 = a square of a picture that refers to another, without numbers
 sw ra,44(sp)
 sw s1,8(sp)
 sw s2,12(sp)
 sw s3,16(sp)
 sw s4,20(sp)
 sw s5,24(sp)
 sw s6,28(sp)
 sw s7,32(sp)
 lw s7,4(a0)
 lhu t9,FMT(zero)
 slti v0,s7,550
 beqz v0,al1
 slti v0,s7,200
 bnez v0,al2
 slti v0,s7,500
 beqz v0,al2
 andi v0,t9,16
 beqz v0,al2
 nop
al1: jal 0x8be0             # nothing in it, as it is
 nop
 b al9
 put 0,zero,1
al2: li v0,9
 sb v0,0xf(a0)              # parts 0 and 3 have numbers
 slti v0,s7,200
 bnez v0,al3                # the mark only for the 8 x 8
 slti v0,s7,500
 sb v0,0x38(a0)
al3: jal 0x8be0
 nop
 put 0,zero,1
 lhu t9,FMT(zero)
 slti v0,s7,200
 bnez v0,al4
 slti v0,s7,500
 bnez v0,al6
 nop
 andi t9,t9,12
 b al5
 addiu s7,s7,-500
al4: move t9,zero
al4a: slti v0,s7,50
 bnez v0,al5
 nop
 addiu s7,s7,-50
 b al4a
 addiu t9,t9,4
al5: sll s7,s7,3            # 4 x 4: eight blocks c = 8 * column + block
 addiu s4,s7,8
al5a: jal wait
 nop
 andi a0,s7,3
 sltiu a0,a0,3
 bnez a0,al5b
 li s6,1
 li a0,1                    # each fourth one has two numbers: 17 at 1, 34 at 3
 sb a0,POS(zero)
 li a0,3
 sb a0,POS+1(zero)
 li a0,17
 sh a0,LV(zero)
 li a0,34
 sh a0,LV+2(zero)
 b al5c
 li s6,2
al5b: andi a0,s7,15
 sb a0,POS(zero)
 andi a0,s7,3
 sll a0,a0,1
 lhu a0,LT(a0)
 sh a0,LV(zero)
al5c: jal four
 nop
 addiu s7,s7,1
 bne s7,s4,al5a
 nop
 b al9
 nop
al6: addiu s7,s7,-200       # 8 x 8: part 0 has one number, at the place s7 & 63
 jal wait
 andi s4,s7,63
 sb s4,POS(zero)
 andi a0,s7,3
 sll a0,a0,1
 lhu a0,LT(a0)
 sh a0,LV(zero)
 jal emit
 li s6,1
 jal wait
 srl a0,s7,6
 srl a0,s7,6
 li v0,2
 beq a0,v0,al7
 li v0,3
 beq a0,v0,al8
 nop
 sb zero,POS(zero)          # part 3: 16 at 0 and 20 at the place (-20 in the last ones)
 li v0,16
 sh v0,LV(zero)
 sb s4,POS+1(zero)
 li v0,20
 sltiu a0,a0,4
 bnez a0,al6a
 nop
 li v0,-20
al6a: sh v0,LV+2(zero)
 sltu s6,zero,s4
 jal emit
 addiu s6,s6,1
 b al9
 nop
al7: li v0,200              # 200, more than fits into 8 bits
 sh v0,LV(zero)
 sb s4,POS(zero)
 jal emit
 li s6,1
 b al9
 nop
al8: move a0,zero           # all places up to this one: 3 -3 3 -3
 li v0,3
al8a: sb a0,POS(a0)
 sll a2,a0,1
 sh v0,LV(a2)
 subu v0,zero,v0
 bne a0,s4,al8a
 addiu a0,a0,1
 jal emit
 move s6,a0
al9: lw ra,44(sp)
 lw s1,8(sp)
 lw s2,12(sp)
 lw s3,16(sp)
 lw s4,20(sp)
 lw s5,24(sp)
 lw s6,28(sp)
 lw s7,32(sp)
 jr ra
 addiu sp,sp,48
four: li a0,1               # one block of 4 x 4, t9 = its order (4, 8)
 put 0,a0,1
 addiu a0,s6,-1
 put 0,a0,4
 move s5,zero
 li t7,-1
fo1: lbu a3,POS(s5)
 andi a0,t9,8
 beqz a0,fo2
 lh v1,LV(zero)
 subu a0,a3,t7
 move t7,a3
 addiu a3,a0,-1
fo2: beqz s5,fo3
 andi a0,t9,4
 lh v1,LV+2(zero)
fo3: beqz a0,fo4
 addiu s5,s5,1
 put 0,v1,8
 b fo5
 put 0,a3,4
fo4: put 0,a3,4
 put 0,v1,8
fo5: bne s5,s6,fo1
 nop
 jr ra
 nop
"""
LEVELS = (20, -20, 12, -33)
FIXED = {0x9624: 0xA2000038, 0xA4B8: 0xA2600038, 0xA614: 0x080025F0, 0x97C0: 0x10400355, 0x97C4: 0x02602021, 0x97C8: 0x0C0024FA, 0x97CC: 0x24050001, 0x97D0: 0x08002946, 0x97D4: 0}      # chipvideo.c's FIX without marks, for the whole images
WAS = {0x8A14: 0x00441025, 0x9770: 0x0521FFD6, 0x986C: 0x03E00008, 0x9870: 0x000015FC, 0x98D8: 0x0C0022F8, 0x98E4: 0x0002007B, 0xA538: 0x9264000F, 0x9D80: 0x35020005, 0x9D84: 0x0043173C}
BEHIND, DATA, SIZE_CODE, SIZE_DATA = 0xA978, 0x2618, 0x3200, 0x2CC0
def programs():
    """name -> words behind the program, {address: new word}, the data from 2A80 to 2CBF"""
    out = {}; T = tables()
    for name, text, sites in (("PROBE", PROBE, {0x9D80: "jal prb", 0x9D84: "nop"}), ("SOFT_B", SOFT + WAIT + EMIT + MARK, {0x9770: "bgez t1,tramp", 0x9D80: "jal res8", 0x9D84: "nop", 0x986C: "j t8sw", 0x9870: "nop", 0x8A14: "j heads"}),
                              ("SOFT_A", SOFT + WAIT + EMIT, {0x9770: "bgez t1,tramp", 0x9D80: "jal res8", 0x9D84: "nop", 0x8A14: "j heads"}), ("ALONE", WAIT + EMIT + ALONE, {0x98D8: "jal alone", 0x98E4: "nop", 0xA538: "move a0,zero", 0x8A14: "j heads"})):
        w, lab = asm(text, BEHIND, {**SYM, "LT": 0x2C80}); w += [0] * (len(w) & 1); end = BEHIND + 4 * len(w); assert end <= 0x8000 + SIZE_CODE, f"{name} {end:x}"
        out[name] = (w, {a: asm(t, a, lab)[0][0] for a, t in sites.items()}, {"PROBE": bytes(0x240), "ALONE": bytes(0x200) + struct.pack("<4h", *LEVELS) + bytes(0x38)}.get(name) or T + bytes(0x40))
    return out
def header(path):
    t = "/* made by chipprog.py */\nstatic const struct { const DWORD *behind; WORD words, sites; struct { WORD at; DWORD was, now; } site[6]; const BYTE *data; } PROGRAMS[] = {\n"; arrays = ""
    for name, (w, s, d) in programs().items():
        assert len(d) == 0x240; arrays += f"static const DWORD P_{name}[] = {{{','.join(map(hex, w))}}}; static const BYTE D_{name}[] = {{{','.join(map(str, d))}}};\n"
        t += f"    {{P_{name}, {len(w)}, {len(s)}, {{{', '.join(f'{{{a:#x}, {WAS[a]:#x}, {x:#x}}}' for a, x in sorted(s.items()))}}}, D_{name}}},\n"
    open(path, "w").write(arrays + t + "};\n")
def image(code, data, name, fmt=0, heads=0, fixed=FIXED):
    """the whole program and its data, as the chip gets them"""
    w, s, d = programs()[name]; c = bytearray(code); assert len(c) == BEHIND - 0x8000 and len(data) in (DATA, 0x2600 + 0x18)
    for a, x in {**fixed, **s}.items(): struct.pack_into("<I", c, a - 0x8000, x)
    m = bytearray(data) + bytes(0x2A80 - DATA) + d; struct.pack_into("<2H", m, SYM["FMT"], fmt, heads); return (bytes(c) + struct.pack(f"<{len(w)}I", *w)).ljust(SIZE_CODE, b"\0"), bytes(m)
if __name__ == "__main__":
    header(sys.argv[1])
    for n, (w, s, d) in programs().items(): print(n, len(w), "words, program", hex(BEHIND - 0x8000 + 4 * len(w)), "of", hex(SIZE_CODE))
