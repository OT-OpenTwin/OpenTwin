// @otlicense
// File: Dimension.h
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

namespace ot
{
    //Quantity logic based on ISO 800000
    // Expression of a Quantity as the product of base quantities
    struct  Dimension 
    {
        // ISQ base quantities: length, mass, time, electric current, thermodynamic temperature, amount of substance and luminous intensity
        int mass = 0, length = 0, time = 0,
            current = 0, temp = 0, amount = 0, intensity = 0, 
            angle = 0; // pseudo-dimension:prevents rad/deg <-> scalar confusion.
        bool operator==(const Dimension& _other) const {
            return mass == _other.mass && length == _other.length && time == _other.time &&
                current == _other.current && temp == _other.temp &&
                amount == _other.amount && intensity == _other.intensity && angle == _other.angle;
        }

        Dimension scaled(int _exp) {
            return { mass * _exp, length * _exp, time * _exp,
                     current * _exp, temp * _exp, amount * _exp, intensity * _exp, angle *_exp };
        }

        Dimension operator+(const Dimension& _other) {
            return { mass + _other.mass, length + _other.length, time + _other.time,
                     current + _other.current, temp + _other.temp,
                     amount + _other.amount, intensity + _other.intensity, angle + _other.angle };
        }
    };

}




