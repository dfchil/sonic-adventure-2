/* The image runs from RAM. Its D and DSG data arrive in place and the
   genuine R/R32 and RSG/RSG32 destination pairs have no payload. All
   resident BSS lies in one unified range cleared word-by-word at startup,
   with hot Ninja globals in O-cache sets 0..255 and matrix_stack pinned to
   sets 256..511 so its MOVCA.L stores never evict them. */
SECTIONS
{
    .text.resident_entry : ALIGN(4)
    {
        __startof_DSGLH = .;
        KEEP(*(.resident.head))
        __endof_DSGLH = .;
        __startof_DSGLE = .;
        KEEP(*(DSGLE))
        __endof_DSGLE = .;
    }
    .cold.resident : ALIGN(4)
    {
        *(.text.unlikely .text.unlikely.*)
    }
    .data.resident : ALIGN(32)
    {
        __startof_D = .;
        *(D .data .data.* .sdata .sdata.* .gnu.linkonce.d.* .gnu.linkonce.s.*)
        . = ALIGN(32);
        __startof_D32 = .;
        *(D32)
        . = ALIGN(4);
        __startof_DSG_INIT_ = .;
        KEEP(*(DSG_INIT_))
        __endof_DSG_INIT_ = .;
        __startof_DSG_END_ = .;
        KEEP(*(DSG_END_))
        __endof_DSG_END_ = .;
        __startof_D_INIT_ = .;
        KEEP(*(D_INIT_))
        __endof_D_INIT_ = .;
        __startof_D_END_ = .;
        KEEP(*(D_END_))
        __endof_D_END_ = .;
        . = ALIGN(32);
        __startof_R = .;
        *(R)
        __endof_R = .;
        . = ALIGN(32);
        __startof_R32 = .;
        *(R32)
        __endof_R32 = .;
    }
    .data.resident_sdk : ALIGN(32)
    {
        __startof_DSG = .;
        *(DSG)
        . = ALIGN(32);
        __startof_DSG32 = .;
        *(DSG32)
        . = ALIGN(32);
        __startof_RSG = .;
        *(RSG)
        __endof_RSG = .;
        . = ALIGN(32);
        __startof_RSG32 = .;
        *(RSG32)
        __endof_RSG32 = .;
    }
    .bss.resident (NOLOAD) : ALIGN(0x4000)
    {
        __startof_$G0 = .;
        *($G0)
        . = ALIGN(32);
        *($G1)
        . = ALIGN(4);
        __startof_B = .;
        *(.bss._nj_parameterkm_ .bss._nj_parameterkm_.*
          .bss._nj_current_matrix_ptr_ .bss._nj_current_matrix_ptr_.*
          .bss._nj_base_matrix_ptr_ .bss._nj_base_matrix_ptr_.*
          .bss._nj_view_matrix_ .bss._nj_view_matrix_.*
          .bss._nj_tmp_local_mtrx_ .bss._nj_tmp_local_mtrx_.*
          .bss._nj_camera_matrix_ .bss._nj_camera_matrix_.*
          .bss._nj_screen_ .bss._nj_screen_.*
          .bss._nj_control_3d_flag_ .bss._nj_control_3d_flag_.*
          .bss._nj_matrix_flag_ .bss._nj_matrix_flag_.*
          .bss._nj_vertex_buf_ .bss._nj_vertex_buf_.*
          .bss._nj_vertex_easy .bss._nj_vertex_easy.*
          .bss._nj_vertex_simple .bss._nj_vertex_simple.*
          .bss._nj_sq_base_ .bss._nj_sq_base_.*
          .bss._nj_listtype_ .bss._nj_listtype_.*
          .bss._nj_cnk_* .bss.nj_lights_*)
        . = ALIGN(4);
        __endof_B = .;
        /* Place matrix_stack alone on the odd 8 KiB half of the 16 KiB O-cache
           (sets 256..511), disjoint from hot Ninja globals in sets 0..255. */
        . = __startof_$G0 + 0x2000;
        __startof_B32 = .;
        *(.resident.matrix .bss.matrix_stack .bss.matrix_stack.*)
        _resident_matrix_end = .;
        . = ALIGN(32);
        *(B32)
        . = ALIGN(4);
        *(B .bss .bss.* .sbss .sbss.* .gnu.linkonce.b.* .gnu.linkonce.sb.* COMMON BSG)
        . = ALIGN(32);
        *(BSG32)
        . = ALIGN(4);
        __endof_B32 = .;
        __startof_BSG = .;
        __endof_BSG = .;
        __startof_BSG32 = .;
        __endof_BSG32 = .;
    }
}
ASSERT(_START_SYS == __startof_DSGLH && _ovg_libhdl == _START_SYS + 64 &&
       __endof_DSGLH == _ovg_libhdl + 32 && __endof_DSGLE == __startof_DSGLE + 32,
       "Resident library handle must lie between its startup records")
ASSERT(__startof_D < __startof_D32, "Resident initialized data missing")
ASSERT(__startof_B < __endof_B32 && _resident_matrix_end == __startof_B32 + 0x2000,
       "Resident BSS or 8 KiB matrix stack missing")
ASSERT(__endof_R32 == __startof_R && __endof_RSG32 == __startof_RSG,
       "Resident initialized data must run in place")
