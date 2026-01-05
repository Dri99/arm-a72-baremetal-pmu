all: app.bin

clean:
	rm app.bin
	rm app.elf

app.bin: start.S main.c
	aarch64-none-elf-gcc \
  		-mcpu=cortex-a72 -march=armv8-a -ffreestanding -nostdlib \
  		-fno-pic -fno-pie -no-pie \
  		-fno-stack-protector \
  		-fno-asynchronous-unwind-tables \
  		-T linker.ld \
  		start.S main.c \
  		-o app.elf
	aarch64-none-elf-objcopy -O binary app.elf app.bin
#	scp app.bin admin@192.168.178.40:~/

install: app.bin
	cp app.bin /media/ubuntuale/71a040b1-f3bd-4153-b972-fcb214b5af6f/
	sync
	umount /media/ubuntuale/71a040b1-f3bd-4153-b972-fcb214b5af6f

net: app.bin
	cp app.bin /tftpboot