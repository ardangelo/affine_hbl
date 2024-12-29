#pragma once

#include <cstddef>
#include <array>
#include <variant>

namespace reg
{

template <typename T, typename Base, size_t address>
class read_write
{
	static_assert(sizeof(Base) == sizeof(T));

public:
	constexpr T Get() const {
		return *reinterpret_cast<T volatile*>(address);
	}

	constexpr void Set(T const& val) const {
		*reinterpret_cast<Base volatile*>(address)
			= *reinterpret_cast<Base const*>(&val);
	}

	constexpr explicit operator Base() const {
		return Get();
	}

	constexpr auto& operator=(T const& val) const {
		Set(val);
		return *this;
	}

	constexpr auto& operator|= (T const& val) const {
		auto new_val = *reinterpret_cast<Base volatile*>(address);
		new_val |= *reinterpret_cast<Base const*>(&val);
		*reinterpret_cast<Base volatile*>(address) = new_val;
		return *this;
	}

	constexpr T operator& (T const& val) const {
		auto result = *reinterpret_cast<Base volatile*>(address);
		result &= *reinterpret_cast<Base const*>(&val);
		return *reinterpret_cast<T*>(&result);
	}

	template <size_t rhs_address>
	constexpr T operator& (read_write<T, Base, rhs_address> const& rhs) const {
		auto result = *reinterpret_cast<Base volatile*>(address);
		result &= *reinterpret_cast<Base volatile*>(rhs_address);
		return *reinterpret_cast<T*>(&result);
	}

	constexpr T volatile* operator-> () const {
		return reinterpret_cast<T volatile*>(address);
	}
};

template <typename T, typename Base, size_t address>
class read_only
{
	static_assert(sizeof(Base) == sizeof(T));

public:
	constexpr Base Raw() const {
		return *reinterpret_cast<Base volatile*>(address);
	}

	constexpr T Get() const {
		return *reinterpret_cast<T volatile*>(address);
	}

	constexpr T volatile* operator-> () const {
		return Get();
	}
};

template <typename T, typename Base, size_t address>
class write_only
{
	static_assert(sizeof(Base) == sizeof(T));

public:
	constexpr void Set(T const& val) const {
		*reinterpret_cast<Base volatile*>(address)
			= *reinterpret_cast<Base const*>(&val);
	}

	constexpr auto& operator=(T const& val) const {
		Set(val);
		return *this;
	}
};

} // namespace reg
