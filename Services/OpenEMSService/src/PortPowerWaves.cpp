// @otlicense
// File: PortPowerWaves.cpp
//
// License:
// Copyright 2026 by OpenTwin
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

#include "PortModeFields.h"

void GeneralPort::writePowerWaves(std::ostream& command)
{
	command << R"PY(
from openEMS.ports import WaveguidePort

def power_wave(port, incident):
    if isinstance(port, GeneralWaveguidePort):
        return port.a if incident else port.b
    # Keep the existing peak-voltage convention for all native port types.
    resistance = np.real(np.asarray(port.Z_ref, dtype=complex))
    if np.any(~np.isfinite(resistance) | (resistance <= 0)):
        raise ValueError(f'Port {port.number}: invalid reference resistance')
    return (port.uf_inc if incident else port.uf_ref)/np.sqrt(2*resistance)

class GeneralWaveguidePort(WaveguidePort):
    """One propagating FIT mode. a and b are peak-phasor power waves in sqrt(W)."""

    def calibrate(self, f0, beta0, impedance, kind, line_impedance=None):
        self.line_impedance = line_impedance
        self.f0, self.beta0, self.z0, self.kind = f0, beta0, impedance, kind
        grid = self.CSX.GetGrid()
        self.unit_length = grid.GetDeltaUnit()
        self.e1 = self._projection(self.E_file, False)
        self.h1 = self._projection(self.H_file, True)
        axis = np.asarray(grid.GetLines(self.exc_ny))
        k = np.argmin(abs(axis - self.stop[self.exc_ny]))
        if not 0 < k < len(axis)-1:
            raise ValueError(f'Port {self.number}: measurement plane must be inside the grid')
        self.axis = axis*self.unit_length
        self.measurement = self.axis[k]
        self.dz = np.diff(self.axis[k-1:k+2])
        if kind == 'fixed':
            print(f'Port {self.number}: using the fixed mode profile and phase velocity at {f0:g} Hz')

    def _projection(self, filename, magnetic):
        # Reproduce ProcessModeMatch: template on primary/dual nodes, fields
        # interpolated to primary nodes, area-weighted unit L2 template.
        with h5py.File(filename, 'r') as f:
            field = np.stack((f['Vx'][:], f['Vy'][:]))
            lines = (f['x'][::2], f['y'][::2])
        weights = []
        region = []
        for axis, local in zip((self.ny_P, self.ny_PP), lines):
            grid = np.asarray(self.CSX.GetGrid().GetLines(axis))
            first = np.argmin(abs(grid - local[0]))
            last = first + len(local) - 1
            if last >= len(grid) or not np.allclose(grid[first:last+1], local, rtol=1e-8, atol=1e-12):
                raise ValueError(f'Port {self.number}: mode grid differs from FDTD grid')
            lo = int(first == 0)
            hi = len(local) - int(magnetic or last == len(grid)-1)
            region.append(slice(lo, hi))
            indices = np.arange(first+lo, first+hi)
            width = (grid[indices+1]-grid[indices] if magnetic else
                     (grid[indices+1]-grid[indices-1])*0.5)
            weights.append(width*self.unit_length)
        area = np.outer(*weights)
        offset = int(magnetic)
        template = field[:,offset::2,offset::2]
        samples = []
        for component in (0, 1):
            # E averages its two neighbouring primal edges along the component.
            # H averages across the component and along propagation (below).
            dim = 1-component if magnetic else component
            edges = field[component].swapaxes(0,dim)[1::2,::2]
            padded = np.pad(edges, ((1,1),(0,0)))
            if magnetic:
                nodes = (padded[:-1]+padded[1:])*0.5
            else:
                widths = np.pad(np.diff(lines[dim]), (1,1), mode='edge')[:,None]
                nodes = (padded[:-1]*widths[1:]+padded[1:]*widths[:-1])/(widths[:-1]+widths[1:])
            samples.append(nodes.swapaxes(0,dim))
        selection = (slice(None), *region)
        t = template[selection]
        norm = np.sqrt(np.sum(area*t*t))
        if not norm > 0:
            raise ValueError(f'Port {self.number}: empty mode matching template')
        response = np.sum(area*t*np.stack(samples)[selection])/norm
        if not np.isfinite(response) or response <= 0:
            raise ValueError(f'Port {self.number}: invalid 1 W probe response')
        return response

    def _half_phase(self, width):
        arg = self.beta_tilde*width*0.5
        if np.any(arg >= 1):
            raise ValueError(f'Port {self.number}: axial cell too large for propagating mode')
        return np.arcsin(arg)

    def phase_between(self, start, stop):
        # Signed phase in increasing grid coordinates (metres). For a graded
        # mesh use the local dispersion relation on each intersected interval.
        lo, hi = sorted((start, stop))
        tol = 1e-10*(self.axis[-1]-self.axis[0])
        if lo < self.axis[0]-tol or hi > self.axis[-1]+tol:
            raise ValueError(f'Port {self.number}: reference plane outside the FDTD mesh')
        overlap = np.minimum(self.axis[1:],hi)-np.maximum(self.axis[:-1],lo)
        phase = np.zeros_like(self.beta_tilde)
        for i in np.flatnonzero(overlap > 0):
            width = self.axis[i+1]-self.axis[i]
            phase += 2*self._half_phase(width)*(overlap[i]/width)
        return phase if stop >= start else -phase

    def CalcPort(self, sim_path, freq, ref_plane_shift=None, signal_type='pulse'):
        freq = np.atleast_1d(np.asarray(freq, dtype=float))
        self.ReadUIData(sim_path, freq, signal_type)
        # The probe stride depends on OverSampling. The H time origin is
        # exactly half a solver step after E, even for decimated traces.
        self.dt = 2*(self.i_time[0]-self.u_time[0])
        if not np.isfinite(self.dt) or self.dt <= 0 or np.any(freq*self.dt >= 0.5):
            raise ValueError(f'Port {self.number}: invalid FDTD time step or frequency')
        ratio = freq*np.sinc(freq*self.dt)/self.f0
        # Homogeneous TE/TM profiles retain their shape. Their electric and
        # magnetic amplitudes scale reciprocally to preserve 1 W.
        beta2 = (self.beta0**2+self.kc**2)*ratio**2-self.kc**2
        if np.any(~np.isfinite(beta2) | (beta2 <= 0)) or np.any(freq <= 0):
            raise ValueError(f'Port {self.number}: power waves require frequencies above cutoff')
        self.beta_tilde = np.sqrt(beta2)
        scale = self.beta0*ratio/self.beta_tilde
        if self.kind == 'TM':
            scale = 1/scale
        self.wave_impedance = self.z0*scale
        # Use the same fixed mode profile as the excitation for quasi-TEM lines.
        self.Z_ref = self.ZL = (self.wave_impedance if self.line_impedance is None
                                else np.full_like(freq, self.line_impedance))
        e = self.uf_tot/(self.e1*np.sqrt(scale))
        h = self.if_tot*np.sqrt(scale)/self.h1
        # ReadUIData uses the individual E/H time stamps. NODE_INTERPOLATE
        # also averages the two staggered H planes on either side of the probe.
        left, right = (self._half_phase(d) for d in self.dz)
        # Local phase constant for the port API. De-embedding uses all cells.
        self.beta = 2*(left+right)/sum(self.dz)
        forward = 0.5*(np.exp(1j*self.direction*left)+np.exp(-1j*self.direction*right))
        if np.any(forward.real <= 1e-8):
            raise ValueError(f'Port {self.number}: insufficient axial resolution')
        self.a = (h + forward.conj()*e)/(2*forward.real)
        self.b = e-self.a
        if ref_plane_shift is not None:
            reference = (self.start[self.exc_ny]+self.direction*ref_plane_shift)*self.unit_length
            phase = np.exp(-1j*self.direction*self.phase_between(self.measurement,reference))
            self.a *= phase
            self.b *= phase.conj()
        self.P_inc = abs(self.a)**2
        self.P_ref = abs(self.b)**2
        self.P_acc = self.P_inc-self.P_ref
        # Equivalent peak voltages/currents for the existing port API.
        voltage = np.sqrt(2*self.Z_ref)
        self.uf_inc, self.uf_ref = voltage*self.a, voltage*self.b
        self.if_inc, self.if_ref = self.uf_inc/self.Z_ref, self.uf_ref/self.Z_ref
        self.uf_tot = self.uf_inc+self.uf_ref
        self.if_tot = self.if_inc-self.if_ref

)PY";
}
