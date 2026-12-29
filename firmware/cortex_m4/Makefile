# Adaptation de l’exemple OpenAMP (ST)
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:
CUBE := ../../.local/STM32CubeMP1
NAME := OpenAMP_FreeRTOS_echo
APP := Projects/STM32MP157C-DK2/Applications/OpenAMP/$(NAME)
IDE := $(CUBE)/$(APP)/SW4STM32/$(NAME)
PROJECT := $(IDE)/.project
SCRIPT := moteur_dsp.ld
OUT := build
ELF := $(OUT)/moteur_optimisation.elf
CROSS := arm-none-eabi-
CC := $(CROSS)gcc
ARCH := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS := -DCORE_CM4 -DSTM32MP157Cxx -DUSE_HAL_DRIVER -D__LOG_TRACE_IO_ \
        -DMETAL_INTERNAL -DMETAL_MAX_DEVICE_REGIONS=2 -DNO_ATOMIC_64_SUPPORT \
        -DVIRTIO_SLAVE_ONLY '-D__packed=__attribute__((__packed__))' '-D__weak=__attribute__((weak))'
RT := Middlewares/Third_Party/FreeRTOS/Source
AMP := Middlewares/Third_Party/OpenAMP
INCS := $(APP)/Inc Drivers/BSP/STM32MP15xx_DISCO Drivers/CMSIS/Device/ST/STM32MP1xx/Include \
        Drivers/CMSIS/Include Drivers/STM32MP1xx_HAL_Driver/Inc Drivers/STM32MP1xx_HAL_Driver/Inc/Legacy \
        $(RT)/CMSIS_RTOS_V2 $(RT)/include $(RT)/portable/GCC/ARM_CM4F \
        $(AMP)/libmetal/lib/include $(AMP)/open-amp/lib/include $(AMP)/virtual_driver
CPPFLAGS := -Idsp_temporel $(DEFS) $(addprefix -I$(CUBE)/,$(INCS))
CFLAGS := -std=gnu11 -Os -g3 -Wall -fcommon -ffunction-sections -fdata-sections
# Les chemins PARENT-n sont relatifs au dossier du fichier .project.
ifneq ($(MAKECMDGOALS),clean)
ifeq ($(wildcard $(PROJECT)),)
$(error Projet ST introuvable : $(PROJECT). Vérifier le chemin CUBE et la présence du projet OpenAMP)
endif
SRC := $(shell sed -nE 's@.*<locationURI>PARENT-([127])-PROJECT_LOC/([^<]+[.][csS])</locationURI>.*@\1/\2@p' "$(PROJECT)" | sed 's@^1/@$(APP)/SW4STM32/@;s@^2/@$(APP)/@;s@^7/@@')
ifeq ($(filter %/startup_stm32mp15xx.s,$(SRC)),)
$(error Fichier de démarrage absent de la liste ST)
endif
ifeq ($(filter %/app_freertos.c,$(SRC)),)
$(error Application FreeRTOS absente de la liste ST)
endif
endif
SRC := $(filter-out $(APP)/Src/main.c,$(SRC))
OBJ := build/temporel.o build/resultat.o build/main_av.o build/av.o  $(addprefix $(OUT)/,$(addsuffix .o,$(SRC)))
.PHONY: all clean check
all: check
build/main_av.c: $(CUBE)/$(APP)/Src/main.c generate.py
	@mkdir -p build
	@python3 generate.py $<
build/main_av.o: build/main_av.c tasks.inc av.h
	@$(CC) $(ARCH) $(CPPFLAGS) -I. $(CFLAGS) -MMD -MP -c $< -o $@
build/av.o: av.c av.h
	@mkdir -p build
	@$(CC) $(ARCH) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
$(OBJ): Makefile fft.mk $(PROJECT)
$(OUT)/%.c.o: $(CUBE)/%.c
	@mkdir -p $(@D)
	@echo CC $(notdir $<)
	@$(CC) $(ARCH) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
$(OUT)/%.s.o: $(CUBE)/%.s
	@mkdir -p $(@D)
	@echo AS $(notdir $<)
	@$(CC) $(ARCH) -g3 -x assembler-with-cpp -c $< -o $@
$(ELF): $(OBJ) $(SCRIPT) $(PROJECT) Makefile
	@echo LD $@
	@$(CC) $(ARCH) --specs=nano.specs --specs=nosys.specs -T$(SCRIPT) \
	  -Wl,--gc-sections,--print-memory-usage,-Map=$(OUT)/moteur_optimisation.map \
	  $(OBJ) -Wl,--start-group -lc -lm -lgcc -Wl,--end-group -o $@
check: $(ELF)
	@$(CROSS)size $<
	@$(CROSS)readelf -SW $< | grep -E '[[:space:]]\.isr_vector[[:space:]]' || { echo "Vecteurs absents"; exit 1; }
	@$(CROSS)readelf -SW $< | grep -E '[[:space:]]\.resource_table[[:space:]]' || { echo "Table OpenAMP absente"; exit 1; }
	@echo "ELF généré et sections présentes : $<"
clean:
	rm -rf build
-include $(OBJ:.o=.d)

build/temporel.o: dsp_temporel/temporel.c dsp_temporel/temporel.h
	@mkdir -p build
	@$(CC) $(ARCH) $(CPPFLAGS) $(CFLAGS) -ffp-contract=off -fstack-usage -MMD -MP -c $< -o $@
build/resultat.o: resultat.c resultat.h av.h dsp_temporel/temporel.h
	@mkdir -p build
	@$(CC) $(ARCH) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
include fft.mk
CPPFLAGS += -DconfigCHECK_FOR_STACK_OVERFLOW=2
CPPFLAGS += -fmacro-prefix-map=../../.local/STM32CubeMP1=../STM32CubeMP1
