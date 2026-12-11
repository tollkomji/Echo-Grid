# Independent entry point and interrupt sources. Reuse the measured kernel.
$(BUILD_DIR)/product.o: CFLAGS += -Dbench=product_only -DvApplicationTickHook=original_hook -DQF_onStartup=product_start -DUSART2_IRQHandler=original_uart -Dqueue_peak=product_peak
$(BUILD_DIR)/echo.o: CFLAGS += -Decho_irq=product_echo
$(BUILD_DIR)/$(TARGET).elf: $(BUILD_DIR)/check.o
OBJECTS += $(BUILD_DIR)/check.o
.PHONY: choose
$(BUILD_DIR)/check.o: ../tools/qdiag/check.c $(BUILD_DIR)/config-$(RATE)-$(EXP) choose
	$(CC) $(CFLAGS) -DCASE=$(CASE) -c $< -o $@
