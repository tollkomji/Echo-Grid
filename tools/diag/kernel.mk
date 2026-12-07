# Selected via -f Makefile -f ../tools/diag/kernel.mk in firmware.
OBJECTS += $(BUILD_DIR)/faults.o
$(BUILD_DIR)/$(TARGET).elf: $(BUILD_DIR)/faults.o
$(BUILD_DIR)/faults.o: ../tools/diag/faults.c $(BUILD_DIR)/config-$(RATE)-$(EXP)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD_DIR)/product.o: CFLAGS += -include ../tools/diag/testing.h
$(BUILD_DIR)/product.o: ../tools/diag/testing.h
