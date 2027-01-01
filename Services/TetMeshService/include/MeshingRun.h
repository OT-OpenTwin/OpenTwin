// @otlicense
// File: MeshingRun.h
// 
// License:
// Copyright 2025 by OpenTwin
//  
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//  
//     http://www.apache.org/licenses/LICENSE-2.0
//  
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
// @otlicense-end

#pragma once

#include <atomic>
#include <mutex>
#include <gmshCancel.h>

// Gmsh has one process-wide model. Keep the reservation for the entire
// selection, including the intervals between two mesh updates.
class MeshingRun
{
public:
	struct Cancelled {};

	MeshingRun()
	{
		std::lock_guard lock(mutex);
		if (state != Idle) return;
		owner = true;
		gmshSetMeshCancellation(0);
		state = Running;
	}

	MeshingRun(const MeshingRun&) = delete;
	MeshingRun& operator=(const MeshingRun&) = delete;

	~MeshingRun()
	{
		if (!owner) return;
		std::lock_guard lock(mutex);
		gmshSetMeshCancellation(0);
		state = Idle;
	}

	bool acquired() const { return owner; }

	static void requestAbort()
	{
		std::lock_guard lock(mutex);
		if (state != Running) return;
		state = Stopping;
		gmshSetMeshCancellation(1);
	}

	static bool cancelled() { return state.load() == Stopping; }
	static void check() { if (cancelled()) throw Cancelled{}; }

	// The old mesh is only replaced after atomically closing the abort window.
	static bool beginCommit()
	{
		std::lock_guard lock(mutex);
		if (state != Running) return false;
		state = Committing;
		return true;
	}

	static bool nextMesh()
	{
		std::lock_guard lock(mutex);
		if (state == Committing) state = Running;
		return state == Running;
	}

private:
	enum State { Idle, Running, Stopping, Committing };
	inline static std::mutex mutex;
	inline static std::atomic<State> state{ Idle };
	bool owner = false;
};
