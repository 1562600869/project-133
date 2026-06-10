# macOS Homebrew libpng 路径 (按需修改)
PNG_PREFIX := $(shell brew --prefix libpng 2>/dev/null)
ifneq ($(PNG_PREFIX),)
  PNG_CFLAGS := -I$(PNG_PREFIX)/include
  PNG_LIBS   := -L$(PNG_PREFIX)/lib -lpng
else
  PNG_CFLAGS :=
  PNG_LIBS   := -lpng
endif

CC = gcc
CFLAGS = -Wall -Wextra -O2 $(PNG_CFLAGS)
LIBS = $(PNG_LIBS) -lz -lm

TARGET = sprite_packer
SRC = src/sprite_packer.c

.PHONY: all clean test

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $< $(LIBS)

test: $(TARGET)
	@echo "生成测试 PNG 图片..."
	python3 gen_test_sprites.py
	@echo ""
	@echo "运行打包工具..."
	./$(TARGET) -o test_sprites/sheet.bmp test_sprites/sprite_*.png
	@echo ""
	@echo "=== 输出文件 ==="
	@ls -lh test_sprites/sheet.bmp test_sprites/sheet.json
	@echo ""
	@echo "=== JSON 内容 ==="
	@cat test_sprites/sheet.json

clean:
	rm -f $(TARGET)
	rm -rf test_sprites
