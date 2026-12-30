# Solar Position Algorithm Library

## Project Description
This library provides a set of tools to calculate the solar position, including azimuth and elevation angles, based on various input parameters such as location and time. It is designed for use in applications requiring precise solar position calculations for optimizing solar energy applications.

## Features
- Fast and accurate calculations of solar positions
- Support for multiple coordinate systems
- Easy-to-use API
- Comprehensive unit tests

## Building
To build the library, use the following commands:

1. Clone the repository:
   ```bash
   git clone https://github.com/petergeelhoed/spa.git
   cd spa
   ```
2. Install dependencies:
   ```bash
   pip install -r requirements.txt
   ```
3. Build the project:
   ```bash
   python setup.py build
   ```

## Cosine fit
`cosine_fit` fits `offset + amplitude * cos(2*pi*(x - x_origin)/period + phase)`
to whitespace-separated `x y` pairs read from stdin (at least four points).

```bash
cmake --workflow --preset debug
./build/cosine_fit < data.txt > residuals.txt       # fit the period
./build/cosine_fit -p 365 < data.txt > residuals.txt # fix the period
```

stdout holds `x` and the residual (`y` minus the fit) in input order; the fitted
parameters and RMSE go to stderr. Without `-p`, periods from twice the median `x`
spacing up to ten times the `x` range are searched.

## General function fit
`function_fit` fits parameters inferred from a command-line expression. The
independent variable is `x`; other identifiers (except `pi` and `e`) are fitted
parameters initialized to 1. Use `--initial=name=value,...` to override starting
values. Supported operators are `+`, `-`, `*`, `/`, and `^`; supported
functions are `sqrt`, `sin`, `cos`, `tan`, `exp`, `log`, and `abs`.

```bash
./build/function_fit --func='a+b*x-sqrt(cI*x)' < data.txt > residuals.txt
./build/function_fit --func='a+b*x' --initial=a=2,b=3 < data.txt > residuals.txt
```

Input uses whitespace-separated `x y` pairs. Standard output contains each `x`
and the residual (`y` minus the fitted value); fitted parameters and RMSE are
written to standard error. Supply more pairs than the expression has fitted
parameters.

The fitter uses a local least-squares search. It may converge to a local
minimum or fail to converge; try different initial values if necessary.

## API Documentation
### `calculate_solar_position(latitude, longitude, datetime)`
Calculates the solar position for the given latitude, longitude, and datetime.

**Parameters:**
- `latitude`: Latitude in degrees.
- `longitude`: Longitude in degrees.
- `datetime`: A datetime object representing the date and time.

**Returns:**
- A dictionary containing `azimuth` and `elevation` angle values.

### `set_location(latitude, longitude)`
Sets the default location for solar position calculations.

**Parameters:**
- `latitude`: Latitude in degrees.
- `longitude`: Longitude in degrees.

## Usage Examples
```python
from spa import calculate_solar_position, set_location

# Set location
set_location(34.0522, -118.2437)  # Los Angeles

# Calculate solar position for a specific datetime
position = calculate_solar_position(34.0522, -118.2437, datetime(2026, 4, 16, 18, 0, 0))
print(f"Azimuth: {position['azimuth']}, Elevation: {position['elevation']}")
```

