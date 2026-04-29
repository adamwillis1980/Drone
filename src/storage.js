import AsyncStorage from '@react-native-async-storage/async-storage';

const KEYS = { plan: 'wt_plan', sessions: 'wt_sessions' };

export async function loadPlan() {
  try {
    const raw = await AsyncStorage.getItem(KEYS.plan);
    return raw ? JSON.parse(raw) : null;
  } catch { return null; }
}

export async function savePlan(plan) {
  await AsyncStorage.setItem(KEYS.plan, JSON.stringify(plan));
}

export async function loadSessions() {
  try {
    const raw = await AsyncStorage.getItem(KEYS.sessions);
    return raw ? JSON.parse(raw) : [];
  } catch { return []; }
}

export async function saveSessions(sessions) {
  await AsyncStorage.setItem(KEYS.sessions, JSON.stringify(sessions));
}

export function getLastSession(sessions, dayId, duration) {
  const matches = sessions.filter(s => s.dayId === dayId && s.duration === duration);
  if (!matches.length) return null;
  return matches.reduce((a, b) => (a.timestamp > b.timestamp ? a : b));
}

export function relativeDate(timestamp) {
  const diff = Math.floor((Date.now() - timestamp) / 86400000);
  if (diff === 0) return 'Today';
  if (diff === 1) return 'Yesterday';
  if (diff < 7)  return `${diff} days ago`;
  return new Date(timestamp).toLocaleDateString('en-GB');
}
