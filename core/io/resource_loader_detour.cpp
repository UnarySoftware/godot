/**************************************************************************/
/*  resource_loader_detour.cpp                                            */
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

#include "core/io/resource_loader_detour.h"

#include "core/object/class_db.h"

RWLock ResourceLoaderDetours::lock;
LocalVector<ResourceLoaderDetours::DetourEntry> ResourceLoaderDetours::detours;
SafeNumeric<uint32_t> ResourceLoaderDetours::detour_count;

void ResourceLoaderDetour::get_recognized_extensions(List<String> *p_extensions) const {
	PackedStringArray exts;
	if (GDVIRTUAL_CALL(_get_recognized_extensions, exts)) {
		for (const String &ext : exts) {
			p_extensions->push_back(ext);
		}
	}
}

Ref<Resource> ResourceLoaderDetour::on_load(const Ref<Resource> &p_resource) {
	Ref<Resource> ret;
	GDVIRTUAL_CALL(_on_load, p_resource, ret);
	return ret;
}

void ResourceLoaderDetour::_bind_methods() {
	GDVIRTUAL_BIND(_get_recognized_extensions);
	GDVIRTUAL_BIND(_on_load, "resource");
}

int ResourceLoaderDetours::_find_detour(const Ref<ResourceLoaderDetour> &p_detour) {
	for (uint32_t i = 0; i < detours.size(); i++) {
		if (detours[i].detour == p_detour) {
			return i;
		}
	}
	return -1;
}

void ResourceLoaderDetours::add_detour(const Ref<ResourceLoaderDetour> &p_detour, bool p_at_front) {
	ERR_FAIL_COND(p_detour.is_null());

	// Query the extensions before taking the lock, as this may run script code.
	List<String> extensions;
	p_detour->get_recognized_extensions(&extensions);

	DetourEntry entry;
	entry.detour = p_detour;
	for (const String &ext : extensions) {
		entry.extensions.insert(ext.trim_prefix(".").to_lower());
	}

	RWLockWrite write(lock);
	ERR_FAIL_COND_MSG(_find_detour(p_detour) != -1, "Resource loader detour is already installed.");

	if (p_at_front) {
		detours.insert(0, entry);
	} else {
		detours.push_back(entry);
	}
	detour_count.set(detours.size());
}

void ResourceLoaderDetours::remove_detour(const Ref<ResourceLoaderDetour> &p_detour) {
	ERR_FAIL_COND(p_detour.is_null());

	RWLockWrite write(lock);
	int index = _find_detour(p_detour);
	if (index == -1) {
		return;
	}

	detours.remove_at(index);
	detour_count.set(detours.size());
}

bool ResourceLoaderDetours::has_detour(const Ref<ResourceLoaderDetour> &p_detour) {
	if (p_detour.is_null()) {
		return false;
	}

	RWLockRead read(lock);
	return _find_detour(p_detour) != -1;
}

Vector<Ref<ResourceLoaderDetour>> ResourceLoaderDetours::get_detours() {
	RWLockRead read(lock);

	Vector<Ref<ResourceLoaderDetour>> ret;
	ret.resize(detours.size());
	for (uint32_t i = 0; i < detours.size(); i++) {
		ret.write[i] = detours[i].detour;
	}
	return ret;
}

void ResourceLoaderDetours::clear() {
	RWLockWrite write(lock);
	detours.clear();
	detour_count.set(0);
}

Ref<Resource> ResourceLoaderDetours::dispatch(const Ref<Resource> &p_resource, const String &p_path) {
	if (detour_count.get() == 0 || p_resource.is_null()) {
		return p_resource;
	}

	const String extension = p_path.get_extension().to_lower();

	// Collect the interested detours first, so the lock isn't held while script runs and
	// so a detour is free to install or uninstall detours (including itself) in on_load().
	LocalVector<Ref<ResourceLoaderDetour>> interested;
	{
		RWLockRead read(lock);
		for (const DetourEntry &entry : detours) {
			if (entry.extensions.is_empty() || entry.extensions.has(extension)) {
				interested.push_back(entry.detour);
			}
		}
	}

	Ref<Resource> resource = p_resource;
	for (const Ref<ResourceLoaderDetour> &detour : interested) {
		Ref<Resource> detoured = detour->on_load(resource);
		if (detoured.is_valid()) {
			resource = detoured;
		}
	}

	return resource;
}
