mov    edx,0x3
cmp    rsi,rdx
jae    out_of_bounds
mov    esi,[rdi+rsi*4]
