#!/bin/kjs
import * as sys from 'sys';
throw new Error((sys.argv[1] || 'recoverable') === 'logon' ? 'simulated logon runtime exception' : 'sample KiJS recoverable application exception');
