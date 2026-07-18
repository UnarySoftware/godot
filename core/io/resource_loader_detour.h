/**************************************************************************/
/*  resource_loader_detour.h                                              */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#pragma once

#include "core/io/resource.h"
#include "core/object/gdvirtual.gen.h"
#include "core/object/ref_counted.h"
#include "core/os/rw_lock.h"
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
#include "core/templates/safe_refcount.h"

// Intercepts every resource produced by a resource format loader, before the
// resource is handed over to whoever requested the load. Implementations get a
// chance to preprocess the resource in place, or to swap it for a different one
// by returning it from `on_load()`.
//
// A detour only sees resources whose path matches one of the extensions it
// declares in `get_recognized_extensions()`, so unrelated loads don't pay for it.
//
// Detours run on whichever thread performed the load, which is often a
// WorkerThreadPool thread, so `on_load()` implementations must be thread-safe.
class ResourceLoaderDetour : public RefCounted {
	GDCLASS(ResourceLoaderDetour, RefCounted);

protected:
	static void _bind_methods();

	GDVIRTUAL0RC(Vector<String>, _get_recognized_extensions)
	GDVIRTUAL1R(Ref<Resource>, _on_load, Ref<Resource>)

public:
	// The file extensions this detour wants to be called for, without the leading
	// dot (e.g. "tres", "res"). Leaving the list empty means every extension.
	virtual void get_recognized_extensions(List<String> *p_extensions) const;

	// Returns the resource to hand over to the load requester. Returning a null
	// reference keeps the resource that was passed in, so an implementation that
	// only mutates the resource in place doesn't have to return anything.
	virtual Ref<Resource> on_load(const Ref<Resource> &p_resource);

	virtual ~ResourceLoaderDetour() {}
};

// Registry of the installed detours, chained in insertion order: each detour
// receives whatever the previous one returned.
class ResourceLoaderDetours {
	struct DetourEntry {
		Ref<ResourceLoaderDetour> detour;
		HashSet<String> extensions; // Lowercase, no leading dot. Empty means every extension.
	};

	static RWLock lock;
	static LocalVector<DetourEntry> detours;
	static SafeNumeric<uint32_t> detour_count; // Lock-free fast path for the common case of no detours.

	// Returns the index of an installed detour, or -1. The lock must be held by the caller.
	static int _find_detour(const Ref<ResourceLoaderDetour> &p_detour);

public:
	// The recognized extensions of the detour are queried once, here. A detour that
	// wants to change the extensions it handles has to be removed and added again.
	static void add_detour(const Ref<ResourceLoaderDetour> &p_detour, bool p_at_front = false);
	static void remove_detour(const Ref<ResourceLoaderDetour> &p_detour);
	static bool has_detour(const Ref<ResourceLoaderDetour> &p_detour);
	static Vector<Ref<ResourceLoaderDetour>> get_detours();
	static void clear();

	// Runs the loaded resource through every detour that recognizes `p_path` and returns
	// the result. Called by ResourceLoader once per completed load. Must not be called with
	// the resource loading mutexes held, as detours can run arbitrary script code.
	static Ref<Resource> dispatch(const Ref<Resource> &p_resource, const String &p_path);
};
