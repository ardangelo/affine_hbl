#pragma once

#include <array>
#include <variant>

namespace reg
{

template <typename T, typename Base, size_t address>
class read_write
{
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
		return Get();
	}
};

template <typename T, typename Base, size_t address>
class read_only
{
public:
	constexpr static auto& Get() {
		return *reinterpret_cast<T volatile*>(address);
	}

	constexpr explicit operator Base() const {
		return Get();
	}

	constexpr T volatile* operator-> () const {
		return Get();
	}
};

template <typename T, typename Base, size_t address>
class write_only
{
public:
	constexpr static void Set(T const& val) {
		*reinterpret_cast<Base volatile*>(address)
			= *reinterpret_cast<Base const*>(&val);
	}

	constexpr auto& operator=(T const& val) const {
		Set(val);
		return *this;
	}
};

} // namespace reg

template <typename Applier, typename Value>
struct io_val
{
	Value value;

	template <typename T>
	auto& operator= (T const raw) {
		value = raw;
		Applier::apply(value);
		return *this;
	}

	template <typename T>
	auto& operator|= (T const raw) {
		value = value | raw;
		Applier::apply(value);
		return *this;
	}

	auto& Get() {
		return value;
	}

	auto const& Get() const {
		return value;
	}
};
