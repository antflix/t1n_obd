import {useEffect, useState} from 'preact/hooks';
import {loadPack, packState} from './dtcpack.js';

// Fault library, downloaded once per version and kept on this device.
export function usePack() {
  const [state, setState] = useState(() => ({pack: packState(), error: null, progress: null}));
  useEffect(() => {
    if (state.pack) return;
    let live = true;
    loadPack({onProgress: (got, total) => live && setState(s => ({...s, progress: total ? got / total : null}))})
      .then(pack => live && setState({pack, error: null, progress: null}))
      .catch(error => live && setState({pack: null, error, progress: null}));
    return () => { live = false; };
  }, []);
  return state;
}
