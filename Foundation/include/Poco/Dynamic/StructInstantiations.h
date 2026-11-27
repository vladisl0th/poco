//
// StructInstantiations.h
//
// Library: Foundation
// Package: Dynamic
// Module:  StructInstantiations
//
// Declares the explicit instantiations of the predefined Struct types and their holders
// in Foundation, so that every user of Struct.h uses them instead of instantiating its
// own copy.
//
// Copyright (c) 2026, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#ifndef Foundation_StructInstantiations_INCLUDED
#define Foundation_StructInstantiations_INCLUDED


#include "Poco/Dynamic/Struct.h"
#include "Poco/OrderedMap.h"
#include "Poco/OrderedSet.h"
#include <functional>
#include <string>


namespace Poco::Dynamic {


// With MinGW, a DLL does not export the inline members of an explicit instantiation,
// so code that uses the template instantiates it itself.
#if !defined(POCO_COMPILER_MINGW)
#if defined(POCO_OS_FAMILY_WINDOWS) && defined(Foundation_EXPORTS)

extern template class Struct<std::string>;
extern template class Struct<int>;

extern template class Struct<std::string, Poco::OrderedMap<std::string, Var, TransparentStringHash, std::equal_to<>>, Poco::OrderedSet<std::string>>;
extern template class Struct<int, OrderedMap<int, Var>, OrderedSet<int>>;

extern template class VarHolderImpl<Struct<std::string>>;
extern template class VarHolderImpl<Struct<int>>;
extern template class VarHolderImpl<Struct<std::string, Poco::OrderedMap<std::string, Var, TransparentStringHash, std::equal_to<>>, Poco::OrderedSet<std::string>>>;
extern template class VarHolderImpl<Struct<int, OrderedMap<int, Var>, OrderedSet<int>>>;

#else

extern template class Foundation_API Struct<std::string>;
extern template class Foundation_API Struct<int>;

extern template class Foundation_API Struct<std::string, Poco::OrderedMap<std::string, Var, TransparentStringHash, std::equal_to<>>, Poco::OrderedSet<std::string>>;
extern template class Foundation_API Struct<int, OrderedMap<int, Var>, OrderedSet<int>>;

extern template class Foundation_API VarHolderImpl<Struct<std::string>>;
extern template class Foundation_API VarHolderImpl<Struct<int>>;
extern template class Foundation_API VarHolderImpl<Struct<std::string, Poco::OrderedMap<std::string, Var, TransparentStringHash, std::equal_to<>>, Poco::OrderedSet<std::string>>>;
extern template class Foundation_API VarHolderImpl<Struct<int, OrderedMap<int, Var>, OrderedSet<int>>>;

#endif
#endif


} // namespace Poco::Dynamic


#endif // Foundation_StructInstantiations_INCLUDED
