/* Generated x86-64 interrupt and exception stubs. */
.text
.p2align 4
.globl larativa_isr_common
larativa_isr_common:
    cld
    pushq %rax
    pushq %rcx
    pushq %rdx
    pushq %rbx
    pushq %rbp
    pushq %rsi
    pushq %rdi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, %rbx
    movq %rbx, %rcx
    andq $-16, %rsp
    subq $32, %rsp
    leaq -8(%rsp), %rdx
    callq larativa_interrupt_dispatch
    /* The dispatcher may return another task's saved interrupt frame. */
    movq %rax, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rdi
    popq %rsi
    popq %rbp
    popq %rbx
    popq %rdx
    popq %rcx
    popq %rax
    addq $16, %rsp
    iretq

.globl larativa_isr_0
larativa_isr_0:
    pushq $0
    pushq $0
    jmp larativa_isr_common

.globl larativa_isr_1
larativa_isr_1:
    pushq $0
    pushq $1
    jmp larativa_isr_common

.globl larativa_isr_2
larativa_isr_2:
    pushq $0
    pushq $2
    jmp larativa_isr_common

.globl larativa_isr_3
larativa_isr_3:
    pushq $0
    pushq $3
    jmp larativa_isr_common

.globl larativa_isr_4
larativa_isr_4:
    pushq $0
    pushq $4
    jmp larativa_isr_common

.globl larativa_isr_5
larativa_isr_5:
    pushq $0
    pushq $5
    jmp larativa_isr_common

.globl larativa_isr_6
larativa_isr_6:
    pushq $0
    pushq $6
    jmp larativa_isr_common

.globl larativa_isr_7
larativa_isr_7:
    pushq $0
    pushq $7
    jmp larativa_isr_common

.globl larativa_isr_8
larativa_isr_8:
    pushq $8
    jmp larativa_isr_common

.globl larativa_isr_9
larativa_isr_9:
    pushq $0
    pushq $9
    jmp larativa_isr_common

.globl larativa_isr_10
larativa_isr_10:
    pushq $10
    jmp larativa_isr_common

.globl larativa_isr_11
larativa_isr_11:
    pushq $11
    jmp larativa_isr_common

.globl larativa_isr_12
larativa_isr_12:
    pushq $12
    jmp larativa_isr_common

.globl larativa_isr_13
larativa_isr_13:
    pushq $13
    jmp larativa_isr_common

.globl larativa_isr_14
larativa_isr_14:
    pushq $14
    jmp larativa_isr_common

.globl larativa_isr_15
larativa_isr_15:
    pushq $0
    pushq $15
    jmp larativa_isr_common

.globl larativa_isr_16
larativa_isr_16:
    pushq $0
    pushq $16
    jmp larativa_isr_common

.globl larativa_isr_17
larativa_isr_17:
    pushq $17
    jmp larativa_isr_common

.globl larativa_isr_18
larativa_isr_18:
    pushq $0
    pushq $18
    jmp larativa_isr_common

.globl larativa_isr_19
larativa_isr_19:
    pushq $0
    pushq $19
    jmp larativa_isr_common

.globl larativa_isr_20
larativa_isr_20:
    pushq $0
    pushq $20
    jmp larativa_isr_common

.globl larativa_isr_21
larativa_isr_21:
    pushq $21
    jmp larativa_isr_common

.globl larativa_isr_22
larativa_isr_22:
    pushq $0
    pushq $22
    jmp larativa_isr_common

.globl larativa_isr_23
larativa_isr_23:
    pushq $0
    pushq $23
    jmp larativa_isr_common

.globl larativa_isr_24
larativa_isr_24:
    pushq $0
    pushq $24
    jmp larativa_isr_common

.globl larativa_isr_25
larativa_isr_25:
    pushq $0
    pushq $25
    jmp larativa_isr_common

.globl larativa_isr_26
larativa_isr_26:
    pushq $0
    pushq $26
    jmp larativa_isr_common

.globl larativa_isr_27
larativa_isr_27:
    pushq $0
    pushq $27
    jmp larativa_isr_common

.globl larativa_isr_28
larativa_isr_28:
    pushq $0
    pushq $28
    jmp larativa_isr_common

.globl larativa_isr_29
larativa_isr_29:
    pushq $29
    jmp larativa_isr_common

.globl larativa_isr_30
larativa_isr_30:
    pushq $30
    jmp larativa_isr_common

.globl larativa_isr_31
larativa_isr_31:
    pushq $0
    pushq $31
    jmp larativa_isr_common

.globl larativa_isr_32
larativa_isr_32:
    pushq $0
    pushq $32
    jmp larativa_isr_common

.globl larativa_isr_33
larativa_isr_33:
    pushq $0
    pushq $33
    jmp larativa_isr_common

.globl larativa_isr_34
larativa_isr_34:
    pushq $0
    pushq $34
    jmp larativa_isr_common

.globl larativa_isr_35
larativa_isr_35:
    pushq $0
    pushq $35
    jmp larativa_isr_common

.globl larativa_isr_36
larativa_isr_36:
    pushq $0
    pushq $36
    jmp larativa_isr_common

.globl larativa_isr_37
larativa_isr_37:
    pushq $0
    pushq $37
    jmp larativa_isr_common

.globl larativa_isr_38
larativa_isr_38:
    pushq $0
    pushq $38
    jmp larativa_isr_common

.globl larativa_isr_39
larativa_isr_39:
    pushq $0
    pushq $39
    jmp larativa_isr_common

.globl larativa_isr_40
larativa_isr_40:
    pushq $0
    pushq $40
    jmp larativa_isr_common

.globl larativa_isr_41
larativa_isr_41:
    pushq $0
    pushq $41
    jmp larativa_isr_common

.globl larativa_isr_42
larativa_isr_42:
    pushq $0
    pushq $42
    jmp larativa_isr_common

.globl larativa_isr_43
larativa_isr_43:
    pushq $0
    pushq $43
    jmp larativa_isr_common

.globl larativa_isr_44
larativa_isr_44:
    pushq $0
    pushq $44
    jmp larativa_isr_common

.globl larativa_isr_45
larativa_isr_45:
    pushq $0
    pushq $45
    jmp larativa_isr_common

.globl larativa_isr_46
larativa_isr_46:
    pushq $0
    pushq $46
    jmp larativa_isr_common

.globl larativa_isr_47
larativa_isr_47:
    pushq $0
    pushq $47
    jmp larativa_isr_common

.globl larativa_isr_48
larativa_isr_48:
    pushq $0
    pushq $48
    jmp larativa_isr_common

.globl larativa_isr_49
larativa_isr_49:
    pushq $0
    pushq $49
    jmp larativa_isr_common

.globl larativa_isr_50
larativa_isr_50:
    pushq $0
    pushq $50
    jmp larativa_isr_common

.globl larativa_isr_51
larativa_isr_51:
    pushq $0
    pushq $51
    jmp larativa_isr_common

.globl larativa_isr_52
larativa_isr_52:
    pushq $0
    pushq $52
    jmp larativa_isr_common

.globl larativa_isr_53
larativa_isr_53:
    pushq $0
    pushq $53
    jmp larativa_isr_common

.globl larativa_isr_54
larativa_isr_54:
    pushq $0
    pushq $54
    jmp larativa_isr_common

.globl larativa_isr_55
larativa_isr_55:
    pushq $0
    pushq $55
    jmp larativa_isr_common

.globl larativa_isr_56
larativa_isr_56:
    pushq $0
    pushq $56
    jmp larativa_isr_common

.globl larativa_isr_57
larativa_isr_57:
    pushq $0
    pushq $57
    jmp larativa_isr_common

.globl larativa_isr_58
larativa_isr_58:
    pushq $0
    pushq $58
    jmp larativa_isr_common

.globl larativa_isr_59
larativa_isr_59:
    pushq $0
    pushq $59
    jmp larativa_isr_common

.globl larativa_isr_60
larativa_isr_60:
    pushq $0
    pushq $60
    jmp larativa_isr_common

.globl larativa_isr_61
larativa_isr_61:
    pushq $0
    pushq $61
    jmp larativa_isr_common

.globl larativa_isr_62
larativa_isr_62:
    pushq $0
    pushq $62
    jmp larativa_isr_common

.globl larativa_isr_63
larativa_isr_63:
    pushq $0
    pushq $63
    jmp larativa_isr_common

.globl larativa_isr_64
larativa_isr_64:
    pushq $0
    pushq $64
    jmp larativa_isr_common

.globl larativa_isr_65
larativa_isr_65:
    pushq $0
    pushq $65
    jmp larativa_isr_common

.globl larativa_isr_66
larativa_isr_66:
    pushq $0
    pushq $66
    jmp larativa_isr_common

.globl larativa_isr_67
larativa_isr_67:
    pushq $0
    pushq $67
    jmp larativa_isr_common

.globl larativa_isr_68
larativa_isr_68:
    pushq $0
    pushq $68
    jmp larativa_isr_common

.globl larativa_isr_69
larativa_isr_69:
    pushq $0
    pushq $69
    jmp larativa_isr_common

.globl larativa_isr_70
larativa_isr_70:
    pushq $0
    pushq $70
    jmp larativa_isr_common

.globl larativa_isr_71
larativa_isr_71:
    pushq $0
    pushq $71
    jmp larativa_isr_common

.globl larativa_isr_72
larativa_isr_72:
    pushq $0
    pushq $72
    jmp larativa_isr_common

.globl larativa_isr_73
larativa_isr_73:
    pushq $0
    pushq $73
    jmp larativa_isr_common

.globl larativa_isr_74
larativa_isr_74:
    pushq $0
    pushq $74
    jmp larativa_isr_common

.globl larativa_isr_75
larativa_isr_75:
    pushq $0
    pushq $75
    jmp larativa_isr_common

.globl larativa_isr_76
larativa_isr_76:
    pushq $0
    pushq $76
    jmp larativa_isr_common

.globl larativa_isr_77
larativa_isr_77:
    pushq $0
    pushq $77
    jmp larativa_isr_common

.globl larativa_isr_78
larativa_isr_78:
    pushq $0
    pushq $78
    jmp larativa_isr_common

.globl larativa_isr_79
larativa_isr_79:
    pushq $0
    pushq $79
    jmp larativa_isr_common

.globl larativa_isr_80
larativa_isr_80:
    pushq $0
    pushq $80
    jmp larativa_isr_common

.globl larativa_isr_81
larativa_isr_81:
    pushq $0
    pushq $81
    jmp larativa_isr_common

.globl larativa_isr_82
larativa_isr_82:
    pushq $0
    pushq $82
    jmp larativa_isr_common

.globl larativa_isr_83
larativa_isr_83:
    pushq $0
    pushq $83
    jmp larativa_isr_common

.globl larativa_isr_84
larativa_isr_84:
    pushq $0
    pushq $84
    jmp larativa_isr_common

.globl larativa_isr_85
larativa_isr_85:
    pushq $0
    pushq $85
    jmp larativa_isr_common

.globl larativa_isr_86
larativa_isr_86:
    pushq $0
    pushq $86
    jmp larativa_isr_common

.globl larativa_isr_87
larativa_isr_87:
    pushq $0
    pushq $87
    jmp larativa_isr_common

.globl larativa_isr_88
larativa_isr_88:
    pushq $0
    pushq $88
    jmp larativa_isr_common

.globl larativa_isr_89
larativa_isr_89:
    pushq $0
    pushq $89
    jmp larativa_isr_common

.globl larativa_isr_90
larativa_isr_90:
    pushq $0
    pushq $90
    jmp larativa_isr_common

.globl larativa_isr_91
larativa_isr_91:
    pushq $0
    pushq $91
    jmp larativa_isr_common

.globl larativa_isr_92
larativa_isr_92:
    pushq $0
    pushq $92
    jmp larativa_isr_common

.globl larativa_isr_93
larativa_isr_93:
    pushq $0
    pushq $93
    jmp larativa_isr_common

.globl larativa_isr_94
larativa_isr_94:
    pushq $0
    pushq $94
    jmp larativa_isr_common

.globl larativa_isr_95
larativa_isr_95:
    pushq $0
    pushq $95
    jmp larativa_isr_common

.globl larativa_isr_96
larativa_isr_96:
    pushq $0
    pushq $96
    jmp larativa_isr_common

.globl larativa_isr_97
larativa_isr_97:
    pushq $0
    pushq $97
    jmp larativa_isr_common

.globl larativa_isr_98
larativa_isr_98:
    pushq $0
    pushq $98
    jmp larativa_isr_common

.globl larativa_isr_99
larativa_isr_99:
    pushq $0
    pushq $99
    jmp larativa_isr_common

.globl larativa_isr_100
larativa_isr_100:
    pushq $0
    pushq $100
    jmp larativa_isr_common

.globl larativa_isr_101
larativa_isr_101:
    pushq $0
    pushq $101
    jmp larativa_isr_common

.globl larativa_isr_102
larativa_isr_102:
    pushq $0
    pushq $102
    jmp larativa_isr_common

.globl larativa_isr_103
larativa_isr_103:
    pushq $0
    pushq $103
    jmp larativa_isr_common

.globl larativa_isr_104
larativa_isr_104:
    pushq $0
    pushq $104
    jmp larativa_isr_common

.globl larativa_isr_105
larativa_isr_105:
    pushq $0
    pushq $105
    jmp larativa_isr_common

.globl larativa_isr_106
larativa_isr_106:
    pushq $0
    pushq $106
    jmp larativa_isr_common

.globl larativa_isr_107
larativa_isr_107:
    pushq $0
    pushq $107
    jmp larativa_isr_common

.globl larativa_isr_108
larativa_isr_108:
    pushq $0
    pushq $108
    jmp larativa_isr_common

.globl larativa_isr_109
larativa_isr_109:
    pushq $0
    pushq $109
    jmp larativa_isr_common

.globl larativa_isr_110
larativa_isr_110:
    pushq $0
    pushq $110
    jmp larativa_isr_common

.globl larativa_isr_111
larativa_isr_111:
    pushq $0
    pushq $111
    jmp larativa_isr_common

.globl larativa_isr_112
larativa_isr_112:
    pushq $0
    pushq $112
    jmp larativa_isr_common

.globl larativa_isr_113
larativa_isr_113:
    pushq $0
    pushq $113
    jmp larativa_isr_common

.globl larativa_isr_114
larativa_isr_114:
    pushq $0
    pushq $114
    jmp larativa_isr_common

.globl larativa_isr_115
larativa_isr_115:
    pushq $0
    pushq $115
    jmp larativa_isr_common

.globl larativa_isr_116
larativa_isr_116:
    pushq $0
    pushq $116
    jmp larativa_isr_common

.globl larativa_isr_117
larativa_isr_117:
    pushq $0
    pushq $117
    jmp larativa_isr_common

.globl larativa_isr_118
larativa_isr_118:
    pushq $0
    pushq $118
    jmp larativa_isr_common

.globl larativa_isr_119
larativa_isr_119:
    pushq $0
    pushq $119
    jmp larativa_isr_common

.globl larativa_isr_120
larativa_isr_120:
    pushq $0
    pushq $120
    jmp larativa_isr_common

.globl larativa_isr_121
larativa_isr_121:
    pushq $0
    pushq $121
    jmp larativa_isr_common

.globl larativa_isr_122
larativa_isr_122:
    pushq $0
    pushq $122
    jmp larativa_isr_common

.globl larativa_isr_123
larativa_isr_123:
    pushq $0
    pushq $123
    jmp larativa_isr_common

.globl larativa_isr_124
larativa_isr_124:
    pushq $0
    pushq $124
    jmp larativa_isr_common

.globl larativa_isr_125
larativa_isr_125:
    pushq $0
    pushq $125
    jmp larativa_isr_common

.globl larativa_isr_126
larativa_isr_126:
    pushq $0
    pushq $126
    jmp larativa_isr_common

.globl larativa_isr_127
larativa_isr_127:
    pushq $0
    pushq $127
    jmp larativa_isr_common

.globl larativa_isr_128
larativa_isr_128:
    pushq $0
    pushq $128
    jmp larativa_isr_common

.globl larativa_isr_129
larativa_isr_129:
    pushq $0
    pushq $129
    jmp larativa_isr_common

.globl larativa_isr_130
larativa_isr_130:
    pushq $0
    pushq $130
    jmp larativa_isr_common

.globl larativa_isr_131
larativa_isr_131:
    pushq $0
    pushq $131
    jmp larativa_isr_common

.globl larativa_isr_132
larativa_isr_132:
    pushq $0
    pushq $132
    jmp larativa_isr_common

.globl larativa_isr_133
larativa_isr_133:
    pushq $0
    pushq $133
    jmp larativa_isr_common

.globl larativa_isr_134
larativa_isr_134:
    pushq $0
    pushq $134
    jmp larativa_isr_common

.globl larativa_isr_135
larativa_isr_135:
    pushq $0
    pushq $135
    jmp larativa_isr_common

.globl larativa_isr_136
larativa_isr_136:
    pushq $0
    pushq $136
    jmp larativa_isr_common

.globl larativa_isr_137
larativa_isr_137:
    pushq $0
    pushq $137
    jmp larativa_isr_common

.globl larativa_isr_138
larativa_isr_138:
    pushq $0
    pushq $138
    jmp larativa_isr_common

.globl larativa_isr_139
larativa_isr_139:
    pushq $0
    pushq $139
    jmp larativa_isr_common

.globl larativa_isr_140
larativa_isr_140:
    pushq $0
    pushq $140
    jmp larativa_isr_common

.globl larativa_isr_141
larativa_isr_141:
    pushq $0
    pushq $141
    jmp larativa_isr_common

.globl larativa_isr_142
larativa_isr_142:
    pushq $0
    pushq $142
    jmp larativa_isr_common

.globl larativa_isr_143
larativa_isr_143:
    pushq $0
    pushq $143
    jmp larativa_isr_common

.globl larativa_isr_144
larativa_isr_144:
    pushq $0
    pushq $144
    jmp larativa_isr_common

.globl larativa_isr_145
larativa_isr_145:
    pushq $0
    pushq $145
    jmp larativa_isr_common

.globl larativa_isr_146
larativa_isr_146:
    pushq $0
    pushq $146
    jmp larativa_isr_common

.globl larativa_isr_147
larativa_isr_147:
    pushq $0
    pushq $147
    jmp larativa_isr_common

.globl larativa_isr_148
larativa_isr_148:
    pushq $0
    pushq $148
    jmp larativa_isr_common

.globl larativa_isr_149
larativa_isr_149:
    pushq $0
    pushq $149
    jmp larativa_isr_common

.globl larativa_isr_150
larativa_isr_150:
    pushq $0
    pushq $150
    jmp larativa_isr_common

.globl larativa_isr_151
larativa_isr_151:
    pushq $0
    pushq $151
    jmp larativa_isr_common

.globl larativa_isr_152
larativa_isr_152:
    pushq $0
    pushq $152
    jmp larativa_isr_common

.globl larativa_isr_153
larativa_isr_153:
    pushq $0
    pushq $153
    jmp larativa_isr_common

.globl larativa_isr_154
larativa_isr_154:
    pushq $0
    pushq $154
    jmp larativa_isr_common

.globl larativa_isr_155
larativa_isr_155:
    pushq $0
    pushq $155
    jmp larativa_isr_common

.globl larativa_isr_156
larativa_isr_156:
    pushq $0
    pushq $156
    jmp larativa_isr_common

.globl larativa_isr_157
larativa_isr_157:
    pushq $0
    pushq $157
    jmp larativa_isr_common

.globl larativa_isr_158
larativa_isr_158:
    pushq $0
    pushq $158
    jmp larativa_isr_common

.globl larativa_isr_159
larativa_isr_159:
    pushq $0
    pushq $159
    jmp larativa_isr_common

.globl larativa_isr_160
larativa_isr_160:
    pushq $0
    pushq $160
    jmp larativa_isr_common

.globl larativa_isr_161
larativa_isr_161:
    pushq $0
    pushq $161
    jmp larativa_isr_common

.globl larativa_isr_162
larativa_isr_162:
    pushq $0
    pushq $162
    jmp larativa_isr_common

.globl larativa_isr_163
larativa_isr_163:
    pushq $0
    pushq $163
    jmp larativa_isr_common

.globl larativa_isr_164
larativa_isr_164:
    pushq $0
    pushq $164
    jmp larativa_isr_common

.globl larativa_isr_165
larativa_isr_165:
    pushq $0
    pushq $165
    jmp larativa_isr_common

.globl larativa_isr_166
larativa_isr_166:
    pushq $0
    pushq $166
    jmp larativa_isr_common

.globl larativa_isr_167
larativa_isr_167:
    pushq $0
    pushq $167
    jmp larativa_isr_common

.globl larativa_isr_168
larativa_isr_168:
    pushq $0
    pushq $168
    jmp larativa_isr_common

.globl larativa_isr_169
larativa_isr_169:
    pushq $0
    pushq $169
    jmp larativa_isr_common

.globl larativa_isr_170
larativa_isr_170:
    pushq $0
    pushq $170
    jmp larativa_isr_common

.globl larativa_isr_171
larativa_isr_171:
    pushq $0
    pushq $171
    jmp larativa_isr_common

.globl larativa_isr_172
larativa_isr_172:
    pushq $0
    pushq $172
    jmp larativa_isr_common

.globl larativa_isr_173
larativa_isr_173:
    pushq $0
    pushq $173
    jmp larativa_isr_common

.globl larativa_isr_174
larativa_isr_174:
    pushq $0
    pushq $174
    jmp larativa_isr_common

.globl larativa_isr_175
larativa_isr_175:
    pushq $0
    pushq $175
    jmp larativa_isr_common

.globl larativa_isr_176
larativa_isr_176:
    pushq $0
    pushq $176
    jmp larativa_isr_common

.globl larativa_isr_177
larativa_isr_177:
    pushq $0
    pushq $177
    jmp larativa_isr_common

.globl larativa_isr_178
larativa_isr_178:
    pushq $0
    pushq $178
    jmp larativa_isr_common

.globl larativa_isr_179
larativa_isr_179:
    pushq $0
    pushq $179
    jmp larativa_isr_common

.globl larativa_isr_180
larativa_isr_180:
    pushq $0
    pushq $180
    jmp larativa_isr_common

.globl larativa_isr_181
larativa_isr_181:
    pushq $0
    pushq $181
    jmp larativa_isr_common

.globl larativa_isr_182
larativa_isr_182:
    pushq $0
    pushq $182
    jmp larativa_isr_common

.globl larativa_isr_183
larativa_isr_183:
    pushq $0
    pushq $183
    jmp larativa_isr_common

.globl larativa_isr_184
larativa_isr_184:
    pushq $0
    pushq $184
    jmp larativa_isr_common

.globl larativa_isr_185
larativa_isr_185:
    pushq $0
    pushq $185
    jmp larativa_isr_common

.globl larativa_isr_186
larativa_isr_186:
    pushq $0
    pushq $186
    jmp larativa_isr_common

.globl larativa_isr_187
larativa_isr_187:
    pushq $0
    pushq $187
    jmp larativa_isr_common

.globl larativa_isr_188
larativa_isr_188:
    pushq $0
    pushq $188
    jmp larativa_isr_common

.globl larativa_isr_189
larativa_isr_189:
    pushq $0
    pushq $189
    jmp larativa_isr_common

.globl larativa_isr_190
larativa_isr_190:
    pushq $0
    pushq $190
    jmp larativa_isr_common

.globl larativa_isr_191
larativa_isr_191:
    pushq $0
    pushq $191
    jmp larativa_isr_common

.globl larativa_isr_192
larativa_isr_192:
    pushq $0
    pushq $192
    jmp larativa_isr_common

.globl larativa_isr_193
larativa_isr_193:
    pushq $0
    pushq $193
    jmp larativa_isr_common

.globl larativa_isr_194
larativa_isr_194:
    pushq $0
    pushq $194
    jmp larativa_isr_common

.globl larativa_isr_195
larativa_isr_195:
    pushq $0
    pushq $195
    jmp larativa_isr_common

.globl larativa_isr_196
larativa_isr_196:
    pushq $0
    pushq $196
    jmp larativa_isr_common

.globl larativa_isr_197
larativa_isr_197:
    pushq $0
    pushq $197
    jmp larativa_isr_common

.globl larativa_isr_198
larativa_isr_198:
    pushq $0
    pushq $198
    jmp larativa_isr_common

.globl larativa_isr_199
larativa_isr_199:
    pushq $0
    pushq $199
    jmp larativa_isr_common

.globl larativa_isr_200
larativa_isr_200:
    pushq $0
    pushq $200
    jmp larativa_isr_common

.globl larativa_isr_201
larativa_isr_201:
    pushq $0
    pushq $201
    jmp larativa_isr_common

.globl larativa_isr_202
larativa_isr_202:
    pushq $0
    pushq $202
    jmp larativa_isr_common

.globl larativa_isr_203
larativa_isr_203:
    pushq $0
    pushq $203
    jmp larativa_isr_common

.globl larativa_isr_204
larativa_isr_204:
    pushq $0
    pushq $204
    jmp larativa_isr_common

.globl larativa_isr_205
larativa_isr_205:
    pushq $0
    pushq $205
    jmp larativa_isr_common

.globl larativa_isr_206
larativa_isr_206:
    pushq $0
    pushq $206
    jmp larativa_isr_common

.globl larativa_isr_207
larativa_isr_207:
    pushq $0
    pushq $207
    jmp larativa_isr_common

.globl larativa_isr_208
larativa_isr_208:
    pushq $0
    pushq $208
    jmp larativa_isr_common

.globl larativa_isr_209
larativa_isr_209:
    pushq $0
    pushq $209
    jmp larativa_isr_common

.globl larativa_isr_210
larativa_isr_210:
    pushq $0
    pushq $210
    jmp larativa_isr_common

.globl larativa_isr_211
larativa_isr_211:
    pushq $0
    pushq $211
    jmp larativa_isr_common

.globl larativa_isr_212
larativa_isr_212:
    pushq $0
    pushq $212
    jmp larativa_isr_common

.globl larativa_isr_213
larativa_isr_213:
    pushq $0
    pushq $213
    jmp larativa_isr_common

.globl larativa_isr_214
larativa_isr_214:
    pushq $0
    pushq $214
    jmp larativa_isr_common

.globl larativa_isr_215
larativa_isr_215:
    pushq $0
    pushq $215
    jmp larativa_isr_common

.globl larativa_isr_216
larativa_isr_216:
    pushq $0
    pushq $216
    jmp larativa_isr_common

.globl larativa_isr_217
larativa_isr_217:
    pushq $0
    pushq $217
    jmp larativa_isr_common

.globl larativa_isr_218
larativa_isr_218:
    pushq $0
    pushq $218
    jmp larativa_isr_common

.globl larativa_isr_219
larativa_isr_219:
    pushq $0
    pushq $219
    jmp larativa_isr_common

.globl larativa_isr_220
larativa_isr_220:
    pushq $0
    pushq $220
    jmp larativa_isr_common

.globl larativa_isr_221
larativa_isr_221:
    pushq $0
    pushq $221
    jmp larativa_isr_common

.globl larativa_isr_222
larativa_isr_222:
    pushq $0
    pushq $222
    jmp larativa_isr_common

.globl larativa_isr_223
larativa_isr_223:
    pushq $0
    pushq $223
    jmp larativa_isr_common

.globl larativa_isr_224
larativa_isr_224:
    pushq $0
    pushq $224
    jmp larativa_isr_common

.globl larativa_isr_225
larativa_isr_225:
    pushq $0
    pushq $225
    jmp larativa_isr_common

.globl larativa_isr_226
larativa_isr_226:
    pushq $0
    pushq $226
    jmp larativa_isr_common

.globl larativa_isr_227
larativa_isr_227:
    pushq $0
    pushq $227
    jmp larativa_isr_common

.globl larativa_isr_228
larativa_isr_228:
    pushq $0
    pushq $228
    jmp larativa_isr_common

.globl larativa_isr_229
larativa_isr_229:
    pushq $0
    pushq $229
    jmp larativa_isr_common

.globl larativa_isr_230
larativa_isr_230:
    pushq $0
    pushq $230
    jmp larativa_isr_common

.globl larativa_isr_231
larativa_isr_231:
    pushq $0
    pushq $231
    jmp larativa_isr_common

.globl larativa_isr_232
larativa_isr_232:
    pushq $0
    pushq $232
    jmp larativa_isr_common

.globl larativa_isr_233
larativa_isr_233:
    pushq $0
    pushq $233
    jmp larativa_isr_common

.globl larativa_isr_234
larativa_isr_234:
    pushq $0
    pushq $234
    jmp larativa_isr_common

.globl larativa_isr_235
larativa_isr_235:
    pushq $0
    pushq $235
    jmp larativa_isr_common

.globl larativa_isr_236
larativa_isr_236:
    pushq $0
    pushq $236
    jmp larativa_isr_common

.globl larativa_isr_237
larativa_isr_237:
    pushq $0
    pushq $237
    jmp larativa_isr_common

.globl larativa_isr_238
larativa_isr_238:
    pushq $0
    pushq $238
    jmp larativa_isr_common

.globl larativa_isr_239
larativa_isr_239:
    pushq $0
    pushq $239
    jmp larativa_isr_common

.globl larativa_isr_240
larativa_isr_240:
    pushq $0
    pushq $240
    jmp larativa_isr_common

.globl larativa_isr_241
larativa_isr_241:
    pushq $0
    pushq $241
    jmp larativa_isr_common

.globl larativa_isr_242
larativa_isr_242:
    pushq $0
    pushq $242
    jmp larativa_isr_common

.globl larativa_isr_243
larativa_isr_243:
    pushq $0
    pushq $243
    jmp larativa_isr_common

.globl larativa_isr_244
larativa_isr_244:
    pushq $0
    pushq $244
    jmp larativa_isr_common

.globl larativa_isr_245
larativa_isr_245:
    pushq $0
    pushq $245
    jmp larativa_isr_common

.globl larativa_isr_246
larativa_isr_246:
    pushq $0
    pushq $246
    jmp larativa_isr_common

.globl larativa_isr_247
larativa_isr_247:
    pushq $0
    pushq $247
    jmp larativa_isr_common

.globl larativa_isr_248
larativa_isr_248:
    pushq $0
    pushq $248
    jmp larativa_isr_common

.globl larativa_isr_249
larativa_isr_249:
    pushq $0
    pushq $249
    jmp larativa_isr_common

.globl larativa_isr_250
larativa_isr_250:
    pushq $0
    pushq $250
    jmp larativa_isr_common

.globl larativa_isr_251
larativa_isr_251:
    pushq $0
    pushq $251
    jmp larativa_isr_common

.globl larativa_isr_252
larativa_isr_252:
    pushq $0
    pushq $252
    jmp larativa_isr_common

.globl larativa_isr_253
larativa_isr_253:
    pushq $0
    pushq $253
    jmp larativa_isr_common

.globl larativa_isr_254
larativa_isr_254:
    pushq $0
    pushq $254
    jmp larativa_isr_common

.globl larativa_isr_255
larativa_isr_255:
    pushq $0
    pushq $255
    jmp larativa_isr_common

.section .rdata,"dr"
.p2align 3
.globl larativa_isr_stub_table
larativa_isr_stub_table:
    .quad larativa_isr_0
    .quad larativa_isr_1
    .quad larativa_isr_2
    .quad larativa_isr_3
    .quad larativa_isr_4
    .quad larativa_isr_5
    .quad larativa_isr_6
    .quad larativa_isr_7
    .quad larativa_isr_8
    .quad larativa_isr_9
    .quad larativa_isr_10
    .quad larativa_isr_11
    .quad larativa_isr_12
    .quad larativa_isr_13
    .quad larativa_isr_14
    .quad larativa_isr_15
    .quad larativa_isr_16
    .quad larativa_isr_17
    .quad larativa_isr_18
    .quad larativa_isr_19
    .quad larativa_isr_20
    .quad larativa_isr_21
    .quad larativa_isr_22
    .quad larativa_isr_23
    .quad larativa_isr_24
    .quad larativa_isr_25
    .quad larativa_isr_26
    .quad larativa_isr_27
    .quad larativa_isr_28
    .quad larativa_isr_29
    .quad larativa_isr_30
    .quad larativa_isr_31
    .quad larativa_isr_32
    .quad larativa_isr_33
    .quad larativa_isr_34
    .quad larativa_isr_35
    .quad larativa_isr_36
    .quad larativa_isr_37
    .quad larativa_isr_38
    .quad larativa_isr_39
    .quad larativa_isr_40
    .quad larativa_isr_41
    .quad larativa_isr_42
    .quad larativa_isr_43
    .quad larativa_isr_44
    .quad larativa_isr_45
    .quad larativa_isr_46
    .quad larativa_isr_47
    .quad larativa_isr_48
    .quad larativa_isr_49
    .quad larativa_isr_50
    .quad larativa_isr_51
    .quad larativa_isr_52
    .quad larativa_isr_53
    .quad larativa_isr_54
    .quad larativa_isr_55
    .quad larativa_isr_56
    .quad larativa_isr_57
    .quad larativa_isr_58
    .quad larativa_isr_59
    .quad larativa_isr_60
    .quad larativa_isr_61
    .quad larativa_isr_62
    .quad larativa_isr_63
    .quad larativa_isr_64
    .quad larativa_isr_65
    .quad larativa_isr_66
    .quad larativa_isr_67
    .quad larativa_isr_68
    .quad larativa_isr_69
    .quad larativa_isr_70
    .quad larativa_isr_71
    .quad larativa_isr_72
    .quad larativa_isr_73
    .quad larativa_isr_74
    .quad larativa_isr_75
    .quad larativa_isr_76
    .quad larativa_isr_77
    .quad larativa_isr_78
    .quad larativa_isr_79
    .quad larativa_isr_80
    .quad larativa_isr_81
    .quad larativa_isr_82
    .quad larativa_isr_83
    .quad larativa_isr_84
    .quad larativa_isr_85
    .quad larativa_isr_86
    .quad larativa_isr_87
    .quad larativa_isr_88
    .quad larativa_isr_89
    .quad larativa_isr_90
    .quad larativa_isr_91
    .quad larativa_isr_92
    .quad larativa_isr_93
    .quad larativa_isr_94
    .quad larativa_isr_95
    .quad larativa_isr_96
    .quad larativa_isr_97
    .quad larativa_isr_98
    .quad larativa_isr_99
    .quad larativa_isr_100
    .quad larativa_isr_101
    .quad larativa_isr_102
    .quad larativa_isr_103
    .quad larativa_isr_104
    .quad larativa_isr_105
    .quad larativa_isr_106
    .quad larativa_isr_107
    .quad larativa_isr_108
    .quad larativa_isr_109
    .quad larativa_isr_110
    .quad larativa_isr_111
    .quad larativa_isr_112
    .quad larativa_isr_113
    .quad larativa_isr_114
    .quad larativa_isr_115
    .quad larativa_isr_116
    .quad larativa_isr_117
    .quad larativa_isr_118
    .quad larativa_isr_119
    .quad larativa_isr_120
    .quad larativa_isr_121
    .quad larativa_isr_122
    .quad larativa_isr_123
    .quad larativa_isr_124
    .quad larativa_isr_125
    .quad larativa_isr_126
    .quad larativa_isr_127
    .quad larativa_isr_128
    .quad larativa_isr_129
    .quad larativa_isr_130
    .quad larativa_isr_131
    .quad larativa_isr_132
    .quad larativa_isr_133
    .quad larativa_isr_134
    .quad larativa_isr_135
    .quad larativa_isr_136
    .quad larativa_isr_137
    .quad larativa_isr_138
    .quad larativa_isr_139
    .quad larativa_isr_140
    .quad larativa_isr_141
    .quad larativa_isr_142
    .quad larativa_isr_143
    .quad larativa_isr_144
    .quad larativa_isr_145
    .quad larativa_isr_146
    .quad larativa_isr_147
    .quad larativa_isr_148
    .quad larativa_isr_149
    .quad larativa_isr_150
    .quad larativa_isr_151
    .quad larativa_isr_152
    .quad larativa_isr_153
    .quad larativa_isr_154
    .quad larativa_isr_155
    .quad larativa_isr_156
    .quad larativa_isr_157
    .quad larativa_isr_158
    .quad larativa_isr_159
    .quad larativa_isr_160
    .quad larativa_isr_161
    .quad larativa_isr_162
    .quad larativa_isr_163
    .quad larativa_isr_164
    .quad larativa_isr_165
    .quad larativa_isr_166
    .quad larativa_isr_167
    .quad larativa_isr_168
    .quad larativa_isr_169
    .quad larativa_isr_170
    .quad larativa_isr_171
    .quad larativa_isr_172
    .quad larativa_isr_173
    .quad larativa_isr_174
    .quad larativa_isr_175
    .quad larativa_isr_176
    .quad larativa_isr_177
    .quad larativa_isr_178
    .quad larativa_isr_179
    .quad larativa_isr_180
    .quad larativa_isr_181
    .quad larativa_isr_182
    .quad larativa_isr_183
    .quad larativa_isr_184
    .quad larativa_isr_185
    .quad larativa_isr_186
    .quad larativa_isr_187
    .quad larativa_isr_188
    .quad larativa_isr_189
    .quad larativa_isr_190
    .quad larativa_isr_191
    .quad larativa_isr_192
    .quad larativa_isr_193
    .quad larativa_isr_194
    .quad larativa_isr_195
    .quad larativa_isr_196
    .quad larativa_isr_197
    .quad larativa_isr_198
    .quad larativa_isr_199
    .quad larativa_isr_200
    .quad larativa_isr_201
    .quad larativa_isr_202
    .quad larativa_isr_203
    .quad larativa_isr_204
    .quad larativa_isr_205
    .quad larativa_isr_206
    .quad larativa_isr_207
    .quad larativa_isr_208
    .quad larativa_isr_209
    .quad larativa_isr_210
    .quad larativa_isr_211
    .quad larativa_isr_212
    .quad larativa_isr_213
    .quad larativa_isr_214
    .quad larativa_isr_215
    .quad larativa_isr_216
    .quad larativa_isr_217
    .quad larativa_isr_218
    .quad larativa_isr_219
    .quad larativa_isr_220
    .quad larativa_isr_221
    .quad larativa_isr_222
    .quad larativa_isr_223
    .quad larativa_isr_224
    .quad larativa_isr_225
    .quad larativa_isr_226
    .quad larativa_isr_227
    .quad larativa_isr_228
    .quad larativa_isr_229
    .quad larativa_isr_230
    .quad larativa_isr_231
    .quad larativa_isr_232
    .quad larativa_isr_233
    .quad larativa_isr_234
    .quad larativa_isr_235
    .quad larativa_isr_236
    .quad larativa_isr_237
    .quad larativa_isr_238
    .quad larativa_isr_239
    .quad larativa_isr_240
    .quad larativa_isr_241
    .quad larativa_isr_242
    .quad larativa_isr_243
    .quad larativa_isr_244
    .quad larativa_isr_245
    .quad larativa_isr_246
    .quad larativa_isr_247
    .quad larativa_isr_248
    .quad larativa_isr_249
    .quad larativa_isr_250
    .quad larativa_isr_251
    .quad larativa_isr_252
    .quad larativa_isr_253
    .quad larativa_isr_254
    .quad larativa_isr_255
