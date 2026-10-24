/*
 * Copyright (C) 2026 SylveonDeko
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <string.h>
#include <stdlib.h>

void *memcpy(void *dst, const void *src, size_t n)
{
	unsigned char *d = dst;
	const unsigned char *s = src;

	if (!(((uintptr_t)d | (uintptr_t)s) & 7))
	{
		while (n >= 32)
		{
			((uint64_t *)d)[0] = ((const uint64_t *)s)[0];
			((uint64_t *)d)[1] = ((const uint64_t *)s)[1];
			((uint64_t *)d)[2] = ((const uint64_t *)s)[2];
			((uint64_t *)d)[3] = ((const uint64_t *)s)[3];
			d += 32;
			s += 32;
			n -= 32;
		}
		while (n >= 8)
		{
			*(uint64_t *)d = *(const uint64_t *)s;
			d += 8;
			s += 8;
			n -= 8;
		}
	}

	while (n--)
		*d++ = *s++;

	return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
	unsigned char *d = dst;
	const unsigned char *s = src;

	if (d <= s || d >= s + n)
		return memcpy(dst, src, n);

	d += n;
	s += n;
	while (n--)
		*--d = *--s;

	return dst;
}

void *memset(void *dst, int c, size_t n)
{
	unsigned char *d = dst;
	uint64_t v = (unsigned char)c;

	v |= v << 8;
	v |= v << 16;
	v |= v << 32;

	if (!((uintptr_t)d & 7))
	{
		while (n >= 32)
		{
			((uint64_t *)d)[0] = v;
			((uint64_t *)d)[1] = v;
			((uint64_t *)d)[2] = v;
			((uint64_t *)d)[3] = v;
			d += 32;
			n -= 32;
		}
		while (n >= 8)
		{
			*(uint64_t *)d = v;
			d += 8;
			n -= 8;
		}
	}

	while (n--)
		*d++ = (unsigned char)c;

	return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
	const unsigned char *x = a, *y = b;

	for (; n; n--, x++, y++)
		if (*x != *y)
			return *x - *y;

	return 0;
}

size_t strlen(const char *s)
{
	const char *p = s;

	while (*p)
		p++;

	return p - s;
}

int strcmp(const char *a, const char *b)
{
	while (*a && *a == *b)
	{
		a++;
		b++;
	}

	return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
	for (; n; n--, a++, b++)
	{
		if (*a != *b)
			return (unsigned char)*a - (unsigned char)*b;
		if (!*a)
			break;
	}

	return 0;
}

static int _lower(int c)
{
	return (c >= 'A' && c <= 'Z') ? c + 32 : c;
}

int strcasecmp(const char *a, const char *b)
{
	while (*a && _lower(*a) == _lower(*b))
	{
		a++;
		b++;
	}

	return _lower((unsigned char)*a) - _lower((unsigned char)*b);
}

int strncasecmp(const char *a, const char *b, size_t n)
{
	for (; n; n--, a++, b++)
	{
		if (_lower(*a) != _lower(*b))
			return _lower((unsigned char)*a) - _lower((unsigned char)*b);
		if (!*a)
			break;
	}

	return 0;
}

char *strcpy(char *dst, const char *src)
{
	char *d = dst;

	while ((*d++ = *src++))
		;

	return dst;
}

char *strncpy(char *dst, const char *src, size_t n)
{
	size_t i = 0;

	for (; i < n && src[i]; i++)
		dst[i] = src[i];
	for (; i < n; i++)
		dst[i] = 0;

	return dst;
}

char *strcat(char *dst, const char *src)
{
	strcpy(dst + strlen(dst), src);

	return dst;
}

char *strchr(const char *s, int c)
{
	for (;; s++)
	{
		if (*s == (char)c)
			return (char *)s;
		if (!*s)
			return NULL;
	}
}

char *strrchr(const char *s, int c)
{
	const char *last = NULL;

	for (;; s++)
	{
		if (*s == (char)c)
			last = s;
		if (!*s)
			return (char *)last;
	}
}

char *strstr(const char *h, const char *n)
{
	size_t len = strlen(n);

	for (; *h; h++)
		if (!strncmp(h, n, len))
			return (char *)h;

	return len ? NULL : (char *)h;
}


long strtol(const char *s, char **end, int base);

unsigned long strtoul(const char *s, char **end, int base)
{
	return (unsigned long)strtol(s, end, base);
}


int abs(int v)
{
	return v < 0 ? -v : v;
}

static void _swap(unsigned char *a, unsigned char *b, size_t size)
{
	while (size--)
	{
		unsigned char t = *a;
		*a++ = *b;
		*b++ = t;
	}
}

void qsort(void *base, size_t num, size_t size, int (*cmp)(const void *, const void *))
{
	unsigned char *p = base;

	for (size_t i = 1; i < num; i++)
		for (size_t j = i; j > 0 && cmp(p + (j - 1) * size, p + j * size) > 0; j--)
			_swap(p + (j - 1) * size, p + j * size, size);
}

char *itoa(int v, char *buf, int base)
{
	char tmp[33];
	int i = 0;
	unsigned int u = v;
	int neg = base == 10 && v < 0;

	if (neg)
		u = -v;
	do
	{
		int d = u % base;
		tmp[i++] = d < 10 ? '0' + d : 'a' + d - 10;
		u /= base;
	} while (u);
	if (neg)
		tmp[i++] = '-';

	char *p = buf;
	while (i)
		*p++ = tmp[--i];
	*p = 0;

	return buf;
}
