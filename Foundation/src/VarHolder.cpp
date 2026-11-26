//
// VarHolder.cpp
//
// Library: Foundation
// Package: Core
// Module:  VarHolder
//
// Copyright (c) 2007, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#include "Poco/Dynamic/VarHolder.h"
#include "Poco/Dynamic/Var.h"
#include "Poco/Dynamic/Struct.h"
#include "Poco/JSONString.h"
#include "Poco/Exception.h"
#include "Poco/Format.h"
#include "Poco/OrderedMap.h"
#include "Poco/OrderedSet.h"
#include "Poco/Types.h"
#include "Poco/UTFString.h"
#include <functional>
#include <string>
#include <typeinfo>


namespace Poco::Dynamic {


#if defined(POCO_OS_FAMILY_WINDOWS) && defined(Foundation_EXPORTS)

template class Foundation_API Struct<std::string>;
template class Foundation_API Struct<int>;

template class Foundation_API Struct<std::string, Poco::OrderedMap<std::string, Var, TransparentStringHash, std::equal_to<>>, Poco::OrderedSet<std::string>>;
template class Foundation_API Struct<int, OrderedMap<int, Var>, OrderedSet<int>>;

#else

template class Struct<std::string>;
template class Struct<int>;

template class Struct<std::string, Poco::OrderedMap<std::string, Var, TransparentStringHash, std::equal_to<>>, Poco::OrderedSet<std::string>>;
template class Struct<int, OrderedMap<int, Var>, OrderedSet<int>>;

#endif


namespace Impl {


void throwRangeException(const std::string& value, const std::type_info& from, const std::type_info& to)
{
	throw RangeException(Poco::format("%s value %s does not fit into %s", demangle(from.name()), value, demangle(to.name())));
}


bool isJSONString(const Var& any)
{
	return any.type() == typeid(std::string) ||
		any.type() == typeid(Poco::UTF16String) ||
		any.type() == typeid(char) ||
		any.type() == typeid(Poco::DateTime) ||
		any.type() == typeid(Poco::LocalDateTime) ||
		any.type() == typeid(Poco::Timestamp) ||
		any.type() == typeid(Poco::UUID);
}


void appendJSONString(std::string& val, const Var& any)
{
	val.append(toJSON(any.convert<std::string>()));
}


void appendJSONKey(std::string& val, const Var& any)
{
	return appendJSONString(val, any);
}


void appendJSONValue(std::string& val, const Var& any, bool wrap)
{
	// isJSONString() compares type_info, so only the rare unwrapped output calls it.
	if (wrap || !isJSONString(any))
	{
		any.appendJSON(val);
	}
	else if (any.isString() && any.size() == 0)
	{
		val.append("\"\"");
	}
	else
	{
		val.append(any.convert<std::string>());
	}
}


} // namespace Impl


} // namespace Poco::Dynamic
