_TEXT SEGMENT

PUBLIC is_rdseed
PUBLIC gen_seeds

; is the RDSEED instruction supported?
is_rdseed PROC
    mov     eax, 1
    cpuid
    shr     ecx, 30
    and     ecx, 1
    mov     eax, ecx
    ret
is_rdseed ENDP

; get seeds: on entry ECX = number of random seeds to get, RDX = pointer to the seed storage space
gen_seeds PROC
  _flush_buffer: 
    rdseed  rax
    jc      _flush_buffer   ; if we get a seed, read another... failure means we've emptied the buffer

  _get_seed:  
    rdseed  rax
    jnc     _get_seed
    mov     [rdx], rax
    add	    rdx, 8
    loop    _get_seed
    ret
gen_seeds ENDP

_TEXT ENDS
END