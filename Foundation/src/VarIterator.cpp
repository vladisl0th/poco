//
// VarIterator.cpp
//
// Library: Foundation
// Package: Dynamic
// Module:  VarIterator
//
// Copyright (c) 2006, Applied Informatics Software Engineering GmbH.
// and Contributors.
//
// SPDX-License-Identifier:	BSL-1.0
//


#include "Poco/Dynamic/VarIterator.h"
#include "Poco/Dynamic/Var.h"
#include "Poco/Exception.h"
#include <cstddef>


namespace Poco::Dynamic::Impl {


namespace {


template <typename V, typename H>
V& elementAt(V& var, H& varHolder, const ElementCursor& cursor, std::size_t position)
{
	auto* pElement = varHolder.element(cursor, position);
	if (pElement != nullptr) return *pElement;

	if (position == 0 && !var.isString()) return var;

	throw RangeException("Index out of bounds.");
}


} // namespace


VarPosition::VarPosition(const Var* pVar, bool positionEnd):
	_pVar(pVar)
{
	if (_pVar == nullptr || _pVar->isEmpty()) throw InvalidAccessException("Cannot create iterator on empty Var");

	if (positionEnd || _pVar->size() == 0) _position = POSITION_END;
}


const Var& VarPosition::holderElement() const
{
	if (_position == POSITION_END) throw InvalidAccessException("End of iterator reached.");

	const VarHolder& varHolder = holder();
	return elementAt(*_pVar, varHolder, _cursor, _position);
}


Var& VarPosition::mutableHolderElement() const
{
	if (_position == POSITION_END) throw InvalidAccessException("End of iterator reached.");

	VarHolder& varHolder = holder();
	// Only a VarIterator calls this, and it is created from a non-const Var.
	return elementAt(const_cast<Var&>(*_pVar), varHolder, _cursor, _position);
}


void VarPosition::advanceInHolder(std::ptrdiff_t n)
{
	const VarHolder& varHolder = holder();
	const std::size_t size = varHolder.size();
	const std::size_t position = target(n, size);
	if (_cursor.state != ElementCursor::State::POSITION) varHolder.moveCursor(_cursor, (position == POSITION_END) ? size : position);
	_position = position;
}


void VarPosition::throwOutOfRange(std::ptrdiff_t n)
{
	if (n > 0) throw RangeException("End of iterator reached.");
	throw RangeException("Beginning of iterator reached.");
}


std::ptrdiff_t VarPosition::distance(const VarPosition& other) const
{
	if (_position == other._position) return 0;

	const std::size_t size = (_position == POSITION_END || other._position == POSITION_END) ? holder().size() : 0;
	const std::size_t position = (_position == POSITION_END) ? size : _position;
	const std::size_t otherPosition = (other._position == POSITION_END) ? size : other._position;
	return static_cast<std::ptrdiff_t>(position) - static_cast<std::ptrdiff_t>(otherPosition);
}


VarHolder& VarPosition::holder() const
{
	VarHolder* pHolder = (_pVar != nullptr) ? _pVar->content() : nullptr;
	if (pHolder == nullptr) throw InvalidAccessException("Can not access empty value.");
	return *pHolder;
}


} // namespace Poco::Dynamic::Impl
