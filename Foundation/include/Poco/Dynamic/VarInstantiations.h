//
// VarInstantiations.h
//
// Library: Foundation
// Package: Dynamic
// Module:  VarInstantiations
//
// Declares the explicit instantiations of the holders of std::vector, std::list and
// std::deque of Var in Foundation, so that every user of Var.h uses them instead of
// instantiating its own copy, and defines the inline VarPosition members that use the
// holder of std::vector<Var>.
//
// Copyright (c) 2026, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#ifndef Foundation_VarInstantiations_INCLUDED
#define Foundation_VarInstantiations_INCLUDED


#include "Poco/Dynamic/Var.h"
#include <deque>
#include <list>
#include <vector>


namespace Poco::Dynamic {


// With MinGW, a DLL does not export the inline members of an explicit instantiation,
// so code that uses the template instantiates it itself.
#if !defined(POCO_COMPILER_MINGW)
#if defined(POCO_OS_FAMILY_WINDOWS) && defined(Foundation_EXPORTS)

extern template class VarHolderImpl<std::vector<Var>>;
extern template class VarHolderImpl<std::list<Var>>;
extern template class VarHolderImpl<std::deque<Var>>;

#else

extern template class Foundation_API VarHolderImpl<std::vector<Var>>;
extern template class Foundation_API VarHolderImpl<std::list<Var>>;
extern template class Foundation_API VarHolderImpl<std::deque<Var>>;

#endif
#endif


///
/// VarPosition members
///
// They complete the holder of std::vector<Var>, so they follow its explicit instantiation
// declaration: GCC ignores the visibility of the declaration for a class that is already complete.

inline const std::vector<Var>* Impl::VarPosition::vectorElements() const
{
	const VarHolderImpl<std::vector<Var>>* pHolder = (_pVar != nullptr) ? _pVar->holderOf<std::vector<Var>>() : nullptr;
	return (pHolder != nullptr) ? &pHolder->value() : nullptr;
}


inline const Var& Impl::VarPosition::element() const
{
	// The elements of a vector need no virtual call; this keeps the iterators as fast as an index.
	if (const std::vector<Var>* pVector = vectorElements(); pVector != nullptr && _position < pVector->size())
		return (*pVector)[_position];
	return holderElement();
}


inline Var& Impl::VarPosition::mutableElement() const
{
	if (const std::vector<Var>* pVector = vectorElements(); pVector != nullptr && _position < pVector->size())
		return const_cast<Var&>((*pVector)[_position]);
	return mutableHolderElement();
}


inline void Impl::VarPosition::advance(std::ptrdiff_t n)
{
	if (const std::vector<Var>* pVector = vectorElements(); pVector != nullptr)
		_position = target(n, pVector->size());
	else
		advanceInHolder(n);
}


} // namespace Poco::Dynamic


#endif // Foundation_VarInstantiations_INCLUDED
