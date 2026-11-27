//
// Struct.h
//
// Library: Foundation
// Package: Dynamic
// Module:  Struct
//
// Definition of the Struct class.
//
// Copyright (c) 2007, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#ifndef Foundation_Struct_INCLUDED
#define Foundation_Struct_INCLUDED


#include "Poco/Foundation.h"
#include "Poco/Dynamic/Var.h"
#include "Poco/Dynamic/VarHolder.h"
#include "Poco/SharedPtr.h"
#include "Poco/OrderedMap.h"
#include "Poco/OrderedSet.h"
#include <functional>
#include <map>
#include <set>
#include <string_view>
#include <type_traits>
#include <utility>


namespace Poco::Dynamic {


namespace Impl {


template <typename S, typename I = typename S::ConstIterator>
void structToJSON(const S& data, std::string& val, bool wrap = true)
	/// Appends data to val as a JSON object (see structToString()).
{
	val.append("{ ");
	I it = data.begin();
	I itEnd = data.end();
	if (!data.empty())
	{
		appendJSONMember(val, it->first, it->second, wrap);
		++it;
	}
	for (; it != itEnd; ++it)
	{
		val.append(", ");
		appendJSONMember(val, it->first, it->second, wrap);
	}
	val.append(" }");
}


} // namespace Impl


template <typename S, typename I = typename S::ConstIterator>
[[nodiscard]] std::string structToString(const S& data, bool wrap = true)
	/// Utility function for converting DynamicStruct to std::string.
	/// Set wrap to false in order to prevent string values wrapping
	/// (useful to prevent JSON fragments from being treated as strings).
{
	std::string val;
	Impl::structToJSON<S, I>(data, val, wrap);
	return val;
}


template <typename K, typename M = std::map<K, Var, std::less<>>, typename S = std::set<K, std::less<>>>
class Struct
	/// Struct allows to define a named collection of Var objects.
	///
	/// Inserting into or erasing from a Struct whose container keeps the
	/// insertion order (OrderedDynamicStruct) invalidates all references,
	/// pointers and iterators to its members; with std::map, only those
	/// to an erased member become invalid. The iterators of such a Struct
	/// give mutable access to a member's value through value()
	/// (it.value() = 1), as their pairs are const.
{
public:
	using Data = M;
	using NameSet = S;
	using Iterator = typename Data::iterator;
	using ConstIterator = typename Data::const_iterator;
	using ValueType = typename Data::value_type;
	using SizeType = typename Data::size_type;
	using InsRetVal = typename std::pair<typename Struct<K, M, S>::Iterator, bool>;
	using Ptr = typename Poco::SharedPtr<Struct<K, M, S>>;
	using LookupKey = std::conditional_t<std::is_same_v<K, std::string> &&
		requires (const Data& data, std::string_view name) { data.find(name); }, std::string_view, const K&>;
		/// The key parameter of the lookup functions: std::string_view if the
		/// container compares string keys with it, so that a lookup by
		/// std::string_view or const char* creates no std::string.

	Struct(): _data()
		/// Creates an empty Struct
	{
	}

	Struct(const Data& val): _data(val)
		/// Creates the Struct from the given value.
	{
	}

	template <typename T>
	Struct(const std::map<K, T>& val)
	{
		assignMap(val);
	}

	template <typename T>
	Struct(const OrderedMap<K, T>& val)
	{
		assignMap(val);
	}

	Struct(const Struct& other) = default;
		/// Creates the Struct from another Struct.

	Struct(Struct&& other) noexcept(std::is_nothrow_move_constructible_v<Data>) = default;
		/// Moves the members of the other Struct into the Struct.

	virtual ~Struct() = default;
		/// Destroys the Struct.

	Struct& operator = (const Struct& other) = default;
		/// Assigns the members of another Struct.

	Struct& operator = (Struct&& other) noexcept(std::is_nothrow_move_assignable_v<Data>) = default;
		/// Moves the members of the other Struct into the Struct.

	[[nodiscard]] inline Var& operator [] (const K& name)
		/// Returns the Var with the given name, creates an entry if not found.
	{
		return _data[name];
	}

	[[nodiscard]] inline Var& operator [] (K&& name)
		/// Returns the Var with the given name, creates an entry with the
		/// moved name if not found.
	{
		return _data[std::move(name)];
	}

	[[nodiscard]] const Var& operator [] (LookupKey name) const
		/// Returns the Var with the given name, throws a
		/// NotFoundException if the data member is not found.
		///
		/// A name that is not a K, such as a std::string_view, also
		/// selects this operator on a non-const Struct, which then
		/// does not insert.
	{
		return at(name);
	}

	[[nodiscard]] Var& at(LookupKey name)
		/// Returns the Var with the given name without inserting it; throws a
		/// NotFoundException naming the member if it is not found.
	{
		return const_cast<Var&>(std::as_const(*this).at(name));
	}

	[[nodiscard]] const Var& at(LookupKey name) const
		/// Returns the Var with the given name, throws a
		/// NotFoundException naming the member if it is not found.
	{
		const auto it = _data.find(name);
		if (it == _data.end()) throwNotFound(name);
		return it->second;
	}

	[[nodiscard]] inline bool contains(LookupKey name) const
		/// Returns true if the Struct contains a member with the given name
	{
		return _data.contains(name);
	}

	[[nodiscard]] inline Iterator find(LookupKey name)
		/// Returns an iterator, pointing to the <name,Var> pair containing
		/// the element, or it returns end() if the member was not found
	{
		return _data.find(name);
	}

	[[nodiscard]] inline ConstIterator find(LookupKey name) const
		/// Returns a const iterator, pointing to the <name,Var> pair containing
		/// the element, or it returns end() if the member was not found
	{
		return _data.find(name);
	}

	[[nodiscard]] inline Iterator end()
		/// Returns the end iterator for the Struct
	{
		return _data.end();
	}

	[[nodiscard]] inline ConstIterator end() const
		/// Returns the end const iterator for the Struct
	{
		return _data.end();
	}

	[[nodiscard]] inline Iterator begin()
		/// Returns the begin iterator for the Struct
	{
		return _data.begin();
	}

	[[nodiscard]] inline ConstIterator begin() const
		/// Returns the begin const iterator for the Struct
	{
		return _data.begin();
	}

	template <typename T>
	inline InsRetVal insert(K key, T&& value)
		/// Inserts a <name, Var> pair into the Struct,
		/// returns a pair containing the iterator and a boolean which
		/// indicates success or not (is true, when insert succeeded, false,
		/// when already another element was present, in this case Iterator
		/// points to that other element)
		///
		/// An rvalue value is moved into the Struct.
	{
		return _data.try_emplace(std::move(key), std::forward<T>(value));
	}

	inline InsRetVal insert(const ValueType& aPair)
		/// Inserts a <name, Var> pair into the Struct,
		/// returns a pair containing the iterator and a boolean which
		/// indicates success or not (is true, when insert succeeded, false,
		/// when already another element was present, in this case Iterator
		/// points to that other element)
	{
		return _data.insert(aPair);
	}

	inline InsRetVal insert(ValueType&& aPair)
		/// Moves a <name, Var> pair into the Struct, like insert(const ValueType&).
	{
		return _data.insert(std::move(aPair));
	}

	template <typename... Args>
	inline InsRetVal tryEmplace(const K& key, Args&&... args)
		/// Inserts a member with the given name whose Var is constructed
		/// from args, if the Struct has no member with that name.
		/// Returns the iterator to the member with the name and true
		/// if it was inserted; args are not used and the name is not copied if it was not.
	{
		return _data.try_emplace(key, std::forward<Args>(args)...);
	}

	template <typename... Args>
	inline InsRetVal tryEmplace(K&& key, Args&&... args)
		/// Like tryEmplace(const K&, Args&&...), but moves the name
		/// into the Struct if the member is inserted.
	{
		return _data.try_emplace(std::move(key), std::forward<Args>(args)...);
	}

	template <typename T>
	inline InsRetVal insertOrAssign(const K& key, T&& value)
		/// Inserts a member with the given name and value, or assigns
		/// the value to the existing member with that name, whose name
		/// is not copied then.
		/// Returns the iterator to the member and true if it was inserted.
	{
		return _data.insert_or_assign(key, std::forward<T>(value));
	}

	template <typename T>
	inline InsRetVal insertOrAssign(K&& key, T&& value)
		/// Like insertOrAssign(const K&, T&&), but moves the name
		/// into the Struct if the member is inserted.
	{
		return _data.insert_or_assign(std::move(key), std::forward<T>(value));
	}

	inline SizeType erase(const K& key)
		/// Erases the element if found, returns number of elements deleted
	{
		return _data.erase(key);
	}

	inline Iterator erase(ConstIterator it)
		/// Erases the element at the given position and returns
		/// the iterator to the element that followed it.
	{
		return _data.erase(it);
	}

	template <typename P>
	inline SizeType eraseIf(P predicate)
		/// Erases every element for which predicate(const ValueType&)
		/// returns true, in one pass, and returns the number of
		/// elements erased.
	{
		return erase_if(_data, std::move(predicate));
	}

	inline void clear()
		/// Remove all elements from the struct
	{
		_data.clear();
	}

	inline void swap(Struct& other) noexcept
		/// Swap content of Struct with another Struct
	{
		_data.swap(other._data);
	}

	[[nodiscard]] inline bool empty() const
		/// Returns true if the Struct doesn't contain any members
	{
		return _data.empty();
	}

	[[nodiscard]] SizeType size() const
		/// Returns the number of members the Struct contains
	{
		return _data.size();
	}

	[[nodiscard]] inline NameSet members() const
		/// Returns a sorted collection containing all member names
	{
		NameSet keys;
		ConstIterator it = begin();
		ConstIterator itEnd = end();
		for (; it != itEnd; ++it) keys.insert(it->first);
		return keys;
	}

	[[nodiscard]] inline Var getVar(const K& key) const
		/// Returns the var value of the element with the given name.
		/// Throws a NotFoundException naming the key if the key does not exist.
	{
		return at(key);
	}

	template <typename DefT = Var>
	[[nodiscard]] inline Var getVar(const K& key, const DefT& defaultValue) const
		/// Returns the var value of the element with the given name.
		/// or defaultValue if none is found.
	{
		ConstIterator it = find(key);
		if (it == end())
		{
			return defaultValue;
		}
		return it->second;
	}

	[[nodiscard]] std::string toString(bool wrap = true) const
		/// Returns the DynamicStruct as string.
		///
		/// To prevent unwanted string wrapping
		/// (eg. when a value is JSON string),
		/// `wrap` should be false. Note, however,
		/// that wrap argument is of a limited utility
		/// because it applies to the entire Struct,
		/// so it should not be relied on when mixed content
		/// (ie. plain string, which should be wrapped,
		/// and JSON-as-string entries, which shouldn't)
		/// is held.
	{
		return structToString<Data, ConstIterator>(_data, wrap);
	}

private:
	template <typename T>
	void assignMap(const T& map)
	{
		using MapConstIterator = typename T::const_iterator;

		MapConstIterator it = map.begin();
		MapConstIterator end = map.end();
		for (; it != end; ++it) _data.insert(ValueType(it->first, Var(it->second)));
	}

	[[noreturn]] static void throwNotFound(LookupKey name)
	{
		if constexpr (std::is_same_v<K, std::string>)
			throw NotFoundException(std::string(name));
		else
			throw NotFoundException(Var(name).toString());
	}

	Data _data;
};


// With MinGW, a DLL does not export the inline members of an explicit instantiation,
// so code that uses the template instantiates it itself.
#if !defined(POCO_COMPILER_MINGW)
#if defined(POCO_OS_FAMILY_WINDOWS) && defined(Foundation_EXPORTS)

extern template class Struct<std::string>;
extern template class Struct<int>;

extern template class Struct<std::string, Poco::OrderedMap<std::string, Var, TransparentStringHash, std::equal_to<>>, Poco::OrderedSet<std::string>>;
extern template class Struct<int, OrderedMap<int, Var>, OrderedSet<int>>;

#else

extern template class Foundation_API Struct<std::string>;
extern template class Foundation_API Struct<int>;

extern template class Foundation_API Struct<std::string, Poco::OrderedMap<std::string, Var, TransparentStringHash, std::equal_to<>>, Poco::OrderedSet<std::string>>;
extern template class Foundation_API Struct<int, OrderedMap<int, Var>, OrderedSet<int>>;

#endif
#endif


namespace Impl {


using VarValueTypes = TypeListConcat<VarHolder::ValueTypes, TypeList<
	Struct<std::string, Poco::OrderedMap<std::string, Var, TransparentStringHash, std::equal_to<>>, Poco::OrderedSet<std::string>>,
	Struct<int, OrderedMap<int, Var>, OrderedSet<int>>>>::HeadType;
	/// VarHolder::ValueTypes followed by the ordered Struct types: the value
	/// types that Var identifies by a type id.


static_assert(Poco::Impl::FOUNDATION_TYPE_ID_BASE + VarValueTypes::length <= Poco::Impl::JSON_TYPE_ID_BASE,
	"the value types of Var must fit into the type id range of Foundation");


template <typename M>
inline constexpr bool IS_ORDERED_MAP = false;
	/// True for a container that keeps its members in insertion order (OrderedMap).


template <typename... Args>
inline constexpr bool IS_ORDERED_MAP<tsl::ordered_map<Args...>> = true;


} // namespace Impl


template <typename K, typename M, typename S>
class VarHolderImpl<Struct<K, M, S>>: public VarHolder
{
public:
	using KeyType = K;
	using MapType = M;
	using SetType = S;
	using ValueType = Struct<KeyType, MapType, SetType>;

	static constexpr bool TRANSPARENT_LOOKUP = std::is_same_v<typename ValueType::LookupKey, std::string_view>;
		/// True if the struct finds members by std::string_view without building a std::string.

	VarHolderImpl(const ValueType& val): _val(val)
	{
	}

	explicit VarHolderImpl(ValueType&& val): _val(std::move(val))
	{
	}

	~VarHolderImpl() override = default;

	static constexpr unsigned char TYPE_ID = Poco::Impl::TYPE_ID_IN<ValueType, Impl::VarValueTypes, Poco::Impl::FOUNDATION_TYPE_ID_BASE>;
		/// The type id from Impl::VarValueTypes, which also lists the ordered Struct types.
	using TypeIdHolder = VarHolderImpl; /// A derived holder does not use this class's TYPE_ID.

	[[nodiscard]] const std::type_info& type() const override
	{
		return typeid(ValueType);
	}

	void convert(Int8&) const override
	{
		throw BadCastException("Cannot cast Struct type to Int8");
	}

	void convert(Int16&) const override
	{
		throw BadCastException("Cannot cast Struct type to Int16");
	}

	void convert(Int32&) const override
	{
		throw BadCastException("Cannot cast Struct type to Int32");
	}

	void convert(Int64&) const override
	{
		throw BadCastException("Cannot cast Struct type to Int64");
	}

	void convert(UInt8&) const override
	{
		throw BadCastException("Cannot cast Struct type to UInt8");
	}

	void convert(UInt16&) const override
	{
		throw BadCastException("Cannot cast Struct type to UInt16");
	}

	void convert(UInt32&) const override
	{
		throw BadCastException("Cannot cast Struct type to UInt32");
	}

	void convert(UInt64&) const override
	{
		throw BadCastException("Cannot cast Struct type to UInt64");
	}

	void convert(bool&) const override
	{
		throw BadCastException("Cannot cast Struct type to bool");
	}

	void convert(float&) const override
	{
		throw BadCastException("Cannot cast Struct type to float");
	}

	void convert(double&) const override
	{
		throw BadCastException("Cannot cast Struct type to double");
	}

	void convert(char&) const override
	{
		throw BadCastException("Cannot cast Struct type to char");
	}

	void convert(std::string& val) const override
	{
		val = structToString(_val);
	}

	void appendJSON(std::string& json) const override
	{
		Impl::structToJSON(_val, json);
	}

	void convert(Poco::DateTime&) const override
	{
		throw BadCastException("Cannot cast Struct type to DateTime");
	}

	void convert(Poco::LocalDateTime&) const override
	{
		throw BadCastException("Cannot cast Struct type to LocalDateTime");
	}

	void convert(Poco::Timestamp&) const override
	{
		throw BadCastException("Cannot cast Struct type to Timestamp");
	}

	[[nodiscard]] VarHolder* clone(Placeholder<VarHolder>* pVarHolder) const override
	{
		return cloneHolder(pVarHolder, _val);
	}

	VarHolder* moveTo(Placeholder<VarHolder>* pVarHolder) noexcept(std::is_nothrow_move_constructible_v<ValueType>) override
	{
		return moveHolder(pVarHolder, _val);
	}

	[[nodiscard]] const ValueType& value() const
	{
		return _val;
	}

	[[nodiscard]] bool isArray() const override
	{
		return false;
	}

	[[nodiscard]] bool isStruct() const override
	{
		return true;
	}

	[[nodiscard]] bool isOrdered() const override
	{
		return Impl::IS_ORDERED_MAP<MapType>;
	}

	[[nodiscard]] bool isInteger() const override
	{
		return false;
	}

	[[nodiscard]] bool isSigned() const override
	{
		return false;
	}

	[[nodiscard]] bool isNumeric() const override
	{
		return false;
	}

	[[nodiscard]] bool isString() const override
	{
		return false;
	}

	[[nodiscard]] std::size_t size() const override
	{
		return _val.size();
	}

	[[nodiscard]] Var& at(std::size_t index) override
	{
		if constexpr (std::is_same_v<KeyType, int>)
			return _val[static_cast<int>(index)];
		else
			return VarHolder::at(index);
	}

	[[nodiscard]] const Var& at(std::size_t index) const override
	{
		if constexpr (std::is_same_v<KeyType, int>)
			return _val[static_cast<int>(index)];
		else
			return VarHolder::at(index);
	}

	[[nodiscard]] Var& at(std::string_view name) override
	{
		if constexpr (std::is_same_v<KeyType, std::string> && TRANSPARENT_LOOKUP)
		{
			// Only a member that must be inserted needs the name as a std::string.
			// The pairs of an ordered struct's iterator are const, its values are not.
			if (const auto it = _val.find(name); it != _val.end()) return const_cast<Var&>(it->second);
			return _val[std::string(name)];
		}
		else if constexpr (std::is_same_v<KeyType, std::string>)
			return _val[std::string(name)];
		else
			return VarHolder::at(name);
	}

	[[nodiscard]] const Var& at(std::string_view name) const override
	{
		if constexpr (std::is_same_v<KeyType, std::string> && TRANSPARENT_LOOKUP)
			return _val.at(name);
		else if constexpr (std::is_same_v<KeyType, std::string>)
			return _val.at(std::string(name));
		else
			return VarHolder::at(name);
	}

	void moveCursor(Impl::ElementCursor& cursor, std::size_t position) const override
	{
		Impl::moveCursor(_val, cursor, position);
	}

	using VarHolder::element;

	[[nodiscard]] const Var* element(const Impl::ElementCursor& cursor, std::size_t position) const override
	{
		return (position < _val.size()) ? &Impl::cursorIterator(_val, cursor, position)->second : nullptr;
	}

private:
	ValueType _val;
};


} // namespace Poco::Dynamic


namespace Poco {


using DynamicStruct = Dynamic::Struct<std::string>;
using OrderedDynamicStruct = Dynamic::Struct<std::string, Poco::OrderedMap<std::string, Dynamic::Var, TransparentStringHash, std::equal_to<>>, Poco::OrderedSet<std::string>>;


} // namespace Poco


#endif // Foundation_Struct_INCLUDED
