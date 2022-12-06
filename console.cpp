#define _GNU_SOURCE
#include <stdlib.h>
#include <stdio.h>

#include <memory>

static void nocash_puts(char const* str)
{
	assert(strlen(str) <= 80);

asm volatile(" \
	.global nocash_buffer \n\t\
	ldr r1, =nocash_buffer \n\t\
	mov r2, #0 \n\t\
.Lcopy_loop: \n\t\
	ldrb r3, [r0, r2] \n\t\
	strb r3, [r1, r2] \n\t\
	cmp r3, #0 \n\t\
	beq .Lcopy_done \n\t\
	add r2, #1 \n\t\
	cmp r2, #80 \n\t\
	bne .Lcopy_loop \n\t\
.Lcopy_done: \n\t\
	mov r12, r12 \n\t\
	b .Lmsg_end \n\t\
	.hword 0x6464 \n\t\
	.hword 0x0 \n\t\
nocash_buffer: \n\t\
	.space 82 \n\t\
.Lmsg_end: \n\t\
	bx lr");
}

template <typename... Args>
static auto format_str(char const* format, Args&&... args)
{
	auto result = std::unique_ptr<char, decltype(&::free)>{nullptr, ::free};

	char *raw = nullptr;
	if (::asprintf(&raw, format, std::forward<Args>(args)...) < 0) {
		return result;
	}
	result = {raw, ::free};
	return result;
}

int main()
{
	auto msg = format_str("hello %d\n", 3);

	while (1) {
		nocash_puts(msg.get());
	}

	return 0;
}
