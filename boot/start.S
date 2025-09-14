.code16
.text
.global _start
_start:
  cli            # clear interuption
  xorw %ax, %ax
  movw %ax, %ds
  movw %ax, %es
  movw %ax, %ss
  inb $0x92, %al # Fast setup A20 Line with port 0x92, necessary or not?
  orb $0x02, %al
  outb %al, $0x92
  lgdt gdt_desc  # loading gdt

  # TODO: WEEK1-os-start, set the lowest bit of cr0
   movl %cr0, %eax   # 读取CR0寄存器
    orl $0x1, %eax    # 设置PE位（最低位）
    movl %eax, %cr0   # 写回CR0寄存器

  ljmp $0x08, $start32 # reload code segment selector and ljmp to start32

.code32
start32:
  movw $0x10, %ax      # setting data segment selector
  movw %ax, %ds
  movw %ax, %es
  movw %ax, %fs
  movw %ax, %ss

  movl $0x1ffffc, %esp # setting esp

  call load_kernel     # call load_kernel in boot.c

.L0:
  jmp .L0              # should never come back

.p2align 2
gdt: # 8 bytes for each table entry, at least 1 entry
  # .word limit[15:0], base[15:0]
  # .byte base[23:16], (0x90|(type)), (0xc0|(limit[19:16])), base[31:24]

  # empty entry
  .word 0, 0
  .byte 0, 0, 0, 0

  # TODO: WEEK1-os-start, code segment entry
  .word 0xffff       # limit[15:0]
    .word 0x0000       # base[15:0]
    .byte 0x00         # base[23:16]
    .byte 0x9a         # 类型：可执行、可读 (0x9a = 10011010b)
    .byte 0xcf         # 粒度：4KB，32位模式 (0xcf = 11001111b)
    .byte 0x00         # base[31:24]
    ///

  # TODO: WEEK1-os-start, data segment entry
  .word 0xffff       # limit[15:0]
    .word 0x0000       # base[15:0]
    .byte 0x00         # base[23:16]
    .byte 0x92         # 类型：可写、可读 (0x92 = 10010010b)
    .byte 0xcf         # 粒度：4KB，32位模式
    .byte 0x00         # base[31:24]
    ///

gdt_desc: # 6 bytes in total
  .word (gdt_desc - gdt - 1) # sizeof(gdt) - 1
  .long gdt # offset, i.e. linear address of the table itself
