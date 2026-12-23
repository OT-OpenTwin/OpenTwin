// @otlicense
// File: BandLimitedExcitation.h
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

#pragma once

// Shared with the integration tests so they execute the exported Python code.
inline constexpr char bandLimitedExcitation[] = R"PY(
def configure_excitation(fdtd, ports, choice, low, high):
    if not 0 <= low < high:
        raise ValueError('Invalid excitation frequency range')
    center = (high+low)/2
    bandwidth = high-low
    if choice == 'Gaussian':
        fdtd.SetGaussExcite(center, bandwidth/2)
        return 0.
    if choice not in ('Automatic', 'Band Limited'):
        raise ValueError(f'Unsupported excitation type: {choice}')

    critical = 0.
    for number, port in ports.items():
        if getattr(port, 'kind', '') == 'fixed':
            print(f'WARNING: Port {number}: no cutoff estimate for an inhomogeneous mode.')
        kc = getattr(port, 'kc', 0.)
        if not kc:
            continue
        # Same transverse wavenumber and material velocity as in CalcPort.
        velocity = port.f0/np.hypot(port.beta0, kc) if hasattr(port, 'beta0') else 299792458/(2*np.pi)
        cutoff = kc*velocity
        if cutoff >= low:
            raise ValueError(f'Port {number}: Fmin must exceed the cutoff frequency ({cutoff:.10g} Hz).')
        if cutoff > critical:
            critical, limiting_port = cutoff, number

    if choice == 'Automatic' and not critical:
        print('Automatic excitation: Gaussian')
        fdtd.SetGaussExcite(center, bandwidth/2)
        return 0.
    if low == 0:
        raise ValueError('Band Limited excitation requires Fmin > 0. Use Gaussian for DC.')
    nominal = bandwidth/10
    width = min(nominal, low-critical)
    duration = 4.5/width
    print('Band-limited excitation (Kaiser window)')
    print(f'  Frequency range: {low:.10g} - {high:.10g} Hz')
    if critical:
        print(f'  Critical cutoff frequency: {critical:.10g} Hz (Port {limiting_port}, Mode 1)')
    print(f'  Transition bandwidth: {width:.8g} Hz')
    print(f'  Excitation duration: {duration*1e9:.6g} ns')
    if width < nominal/10:
        reason = 'the cutoff frequency' if critical else 'DC'
        print(f'WARNING: Fmin is very close to {reason}. The long excitation may significantly '
              'increase simulation time. Consider increasing Fmin.')

    # Normalized time x in [-1,1]. Horner series for I0(6.5*sqrt(1-x*x)).
    x = f'(2*t/{duration}-1)'
    window = '1'
    for k in range(18, 0, -1):
        window = f'(1+{(3.25/k)**2}*(1-{x}^2)*{window})'
    arg = f'({np.pi*(bandwidth+width)*duration/2}*{x})'
    sinc = f'if(abs({arg})<1e-7,1,sin({arg})/{arg})'
    carrier = f'cos({2*np.pi*center}*(t-{duration/2}))'
    expr = f'if(t<{duration},{sinc}*{carrier}*{window}/{np.i0(6.5)},0)'
    # openEMS 0.37.0 derives the field sampling interval from f0 even for
    # custom signals. The carrier is already defined by the expression.
    upper_edge = high + width
    fdtd.SetCustomExcite(expr, upper_edge, upper_edge)
    fdtd.SetEndCriteria(0)
    return duration

def run_excitation(fdtd, path, index, duration, max_steps, **kwargs):
    # OpenTwin's openEMS build excludes the absorbing layers from both the
    # native Gaussian stop criterion and the energy reported to our monitor.
    kwargs['exclude_pml_energy'] = True
    folder = Path(path).resolve()
    abort = folder / 'ABORT'
    abort.unlink(missing_ok=True)
    stats = folder / 'openEMS_stats.txt'
    stats.unlink(missing_ok=True)
    # SubprocessManager monitors the native progress lines for this run.
    try:
        if duration:
            print(f'OT_KAISER {index} {duration} {max_steps}', flush=True)
            kwargs['dump_statistics'] = True
        else:
            print(f'OT_GAUSS {index}', flush=True)
        status = fdtd.Run(str(folder), cleanup=False, **kwargs)
        if not duration or (folder.parent / 'ABORT').exists():
            return
        if status:
            raise RuntimeError('openEMS setup failed')
        values = np.loadtxt(stats, comments='%')
        if values[3] <= duration:
            raise RuntimeError('Simulation ended before the excitation could decay. Increase Max. timesteps.')
        if values[2] >= max_steps:
            print('WARNING: Maximum number of timesteps reached. Check the remaining field energy.')
    finally:
        abort.unlink(missing_ok=True)
)PY";
