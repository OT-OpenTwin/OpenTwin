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
        # Select the complementary field for each OpenTwin FIT probe.
        # Keep the electric excitation and signed current weight intact.
        for name, code, profile in ((self.U_filenames[0], 12, self.H_file),
                                    (self.I_filenames[0], 13, self.E_file)):
            probe, = self.CSX.GetPropertiesByName(name)
            probe.SetProbeType(code)
            probe.SetModeFile(profile)
        self.profiles = None
        self.projection_power = self._projection_power(self.E_file, self.H_file)
        axis = np.asarray(grid.GetLines(self.exc_ny))
        k = np.argmin(abs(axis - self.stop[self.exc_ny]))
        if not 0 < k < len(axis)-1:
            raise ValueError(f'Port {self.number}: measurement plane must be inside the grid')
        self.axis = axis*self.unit_length
        self.measurement = self.axis[k]
        self.dz = np.diff(self.axis[k-1:k+2])

    def configure_profiles(self, profiles):
        # Reuse the port's two probes for the lowest knot. Its single
        # excitation still uses the user-selected profile and frequency.
        self.profiles = profiles
        self.knots = np.array([p[0] for p in profiles], dtype=float)
        self.powers, self.cross = [], []
        self.sample_files = []
        start = self.start.copy()
        start[self.exc_ny] = self.stop[self.exc_ny]
        for j, (_, _, _, _, _, root) in enumerate(profiles):
            e, h = root+'_E.h5', root+'_H.h5'
            self.powers.append(self._projection_power(e, h))
            if j:
                prev = profiles[j-1][-1]
                self.cross.append(self._projection_power(prev+'_E.h5', h)
                                  + self._projection_power(e, prev+'_H.h5'))
            files = []
            for base, code, profile, weight in ((self.U_filenames[0], 12, h, 1),
                                                 (self.I_filenames[0], 13, e, self.direction)):
                name = base if not j else f'{base}_fit_{j}'
                if j:
                    probe = self._AddProbe(self.CSX, name, p_type=code, weight=weight)
                    probe.AddBox(start, self.stop)
                    self.port_props.append(probe)
                else:
                    probe, = self.CSX.GetPropertiesByName(name)
                probe.SetModeFile(profile)
                files.append(name)
            self.sample_files.append(files)
        print(f'Port {self.number}: {len(profiles)} adaptive FIT profiles (0.1% tolerance)')

    def _adaptive_waves(self, path, freq, signal_type):
        from openEMS.ports import UI_data
        # Interpolate complex overlaps, not absolute values or S-parameters.
        squared = self.knots**2
        x = np.clip(freq**2, squared[0], squared[-1])
        hi = np.searchsorted(squared, x).clip(1, len(squared)-1)
        lo = hi-1
        t = (x-squared[lo])/(squared[hi]-squared[lo])
        def blend(values):
            a = np.asarray(values)
            return (1-t)*a[lo]+t*a[hi]

        e = np.zeros_like(freq, dtype=complex)
        h = np.zeros_like(e)
        for j, files in enumerate(self.sample_files):
            indices = np.flatnonzero((lo == j) | (hi == j))
            if not len(indices):
                continue
            weight = np.where(lo[indices] == j, 1-t[indices], t[indices])
            if j:
                u, i = UI_data(files, path, freq[indices], signal_type).ui_f_val
            else:
                u, i = self.uf_tot[indices], self.if_tot[indices]
            e[indices] += weight*u
            h[indices] += weight*i

        # Interpolation changes both the 1 W profile norm and the part
        # observable on complete dual edges. Retain the mixed E/H terms.
        full = 1 + 2*t*(1-t)*(np.asarray([p[4] for p in self.profiles])[hi]-1)
        powers = np.asarray(self.powers)
        measured = ((1-t)**2*powers[lo] + t*t*powers[hi]
                    + t*(1-t)*np.asarray(self.cross)[lo])
        if np.any(full <= 0) or np.any(measured <= 0):
            raise ValueError(f'Port {self.number}: invalid interpolated modal power')
        factor = np.sqrt(full)/measured
        self.beta_tilde = freq*np.sinc(freq*self.dt)*blend([p[1]/p[0] for p in self.profiles])
        self.wave_impedance = blend([p[2] for p in self.profiles])
        line = [p[3] for p in self.profiles]
        self.Z_ref = self.ZL = (blend(line) if None not in line else self.wave_impedance)
        return factor*e, factor*h

    def _projection_power(self, e_file, h_file):
        # The solver normalizes to 1 W. Only complete dual edges have
        # FDTD samples, so omit half edges on magnetic side walls.
        with h5py.File(e_file, 'r') as e, h5py.File(h_file, 'r') as h:
            widths = []
            for axis, key in ((self.ny_P, 'x'), (self.ny_PP, 'y')):
                grid = np.asarray(self.CSX.GetGrid().GetLines(axis))
                local = e[key][::2]
                first = np.argmin(abs(grid - local[0]))
                actual = grid[first:first+len(local)]
                if (len(actual) != len(local) or not np.array_equal(e[key][:], h[key][:])
                        or not np.allclose(actual, local, rtol=1e-8, atol=1e-12)):
                    raise ValueError(f'Port {self.number}: mode grid differs from FDTD grid')
                widths.append(np.diff(actual)*self.unit_length)
            du, dv = widths
            area_u = np.outer(du, (dv[:-1]+dv[1:])*0.5)
            area_v = np.outer((du[:-1]+du[1:])*0.5, dv)
            power = 0.5*(np.sum(e['Vx'][1::2,2:-2:2]*h['Vy'][1::2,2:-2:2]*area_u)
                         - np.sum(e['Vy'][2:-2:2,1::2]*h['Vx'][2:-2:2,1::2]*area_v))
        if not np.isfinite(power) or power <= 0:
            raise ValueError(f'Port {self.number}: invalid FIT cross power')
        return power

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
        if np.any(~np.isfinite(freq)) or np.any(freq <= 0):
            raise ValueError(f'Port {self.number}: invalid frequency')
        if self.profiles:
            e, h = self._adaptive_waves(sim_path, freq, signal_type)
            # Time plots show one physical projection at the first knot.
            z = self.profiles[0][3] or self.profiles[0][2]
            power = self.powers[0]
        else:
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
            e = self.uf_tot/(self.projection_power*np.sqrt(scale))
            h = self.if_tot*np.sqrt(scale)/self.projection_power
            z = self.z0 if self.line_impedance is None else self.line_impedance
            power = self.projection_power
        self.ut_tot = self.ut_tot*np.sqrt(2*z)/power
        self.it_tot = self.it_tot*np.sqrt(2/z)/power
        # Probe 13 averages the two staggered H planes along propagation.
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
