DSP := Drivers/CMSIS/DSP
CPPFLAGS += -I$(CUBE)/$(DSP)/Include -DARM_MATH_CM4

FFT_SRC := \
 $(DSP)/Source/CommonTables/arm_common_tables.c \
 $(DSP)/Source/CommonTables/arm_const_structs.c \
 $(DSP)/Source/TransformFunctions/arm_rfft_fast_f32.c \
 $(DSP)/Source/TransformFunctions/arm_cfft_f32.c \
 $(DSP)/Source/TransformFunctions/arm_cfft_radix8_f32.c \
 $(DSP)/Source/ComplexMathFunctions/arm_cmplx_mag_f32.c

FFT_OBJ := $(addprefix build/,$(addsuffix .o,$(FFT_SRC)))
FFT_OBJ += build/arm_bitreversal2.o
OBJ += $(FFT_OBJ)

build/arm_bitreversal2.o: $(CUBE)/$(DSP)/Source/TransformFunctions/arm_bitreversal2.S
	@mkdir -p build
	@$(CC) $(ARCH) -c $< -o $@

$(ELF): $(FFT_OBJ)
$(FFT_OBJ): CPPFLAGS += -D__FPU_PRESENT=1U

CPPFLAGS += -Idsp_profil

OBJ += build/frequentiel.o

build/frequentiel.o: dsp_profil/frequentiel.c dsp_profil/frequentiel.h dsp_profil/hann_lut.h
	@mkdir -p build
	@$(CC) $(ARCH) $(CPPFLAGS) $(CFLAGS) -fstack-usage -c $< -o $@

$(ELF): build/frequentiel.o
