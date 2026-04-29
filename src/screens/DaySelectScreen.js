import React, { useState, useCallback } from 'react';
import {
  View, Text, TouchableOpacity, StyleSheet, ScrollView,
} from 'react-native';
import { useFocusEffect } from '@react-navigation/native';
import { SafeAreaView } from 'react-native-safe-area-context';
import { loadSessions, getLastSession, relativeDate } from '../storage';
import { colors } from '../theme';

export default function DaySelectScreen({ navigation, route }) {
  const { day } = route.params;
  const [sessions, setSessions] = useState([]);

  useFocusEffect(
    useCallback(() => {
      let active = true;
      loadSessions().then(s => { if (active) setSessions(s); });
      return () => { active = false; };
    }, [])
  );

  const last30 = getLastSession(sessions, day.id, '30min');
  const last45 = getLastSession(sessions, day.id, '45min');

  function DurationCard({ duration, count, lastSession }) {
    const mins = duration === '30min' ? 30 : 45;
    return (
      <TouchableOpacity
        style={s.durationCard}
        onPress={() => navigation.navigate('Workout', { day, duration })}
        activeOpacity={0.75}
      >
        <Text style={s.durationTime}>{mins}</Text>
        <Text style={s.durationLabel}>minutes</Text>
        <Text style={s.durationMeta}>{count} exercises</Text>
        <Text style={s.durationLast}>
          {lastSession ? 'Last: ' + relativeDate(lastSession.timestamp) : 'Fresh start'}
        </Text>
      </TouchableOpacity>
    );
  }

  return (
    <SafeAreaView style={s.container} edges={['bottom']}>
      <ScrollView contentContainerStyle={s.content}>
        <Text style={s.prompt}>Choose your session length for today:</Text>
        <View style={s.grid}>
          <DurationCard
            duration="30min"
            count={day['30min']?.length || 0}
            lastSession={last30}
          />
          <DurationCard
            duration="45min"
            count={day['45min']?.length || 0}
            lastSession={last45}
          />
        </View>
      </ScrollView>
    </SafeAreaView>
  );
}

const s = StyleSheet.create({
  container:    { flex: 1, backgroundColor: colors.bg },
  content:      { padding: 20 },
  prompt:       { fontSize: 15, color: colors.muted, marginBottom: 20 },
  grid:         { flexDirection: 'row', gap: 14 },
  durationCard: {
    flex: 1,
    backgroundColor: colors.card,
    borderRadius: 16,
    padding: 24,
    alignItems: 'center',
    borderWidth: 2,
    borderColor: colors.border,
    shadowColor: '#000',
    shadowOpacity: 0.07,
    shadowRadius: 4,
    shadowOffset: { width: 0, height: 1 },
    elevation: 2,
  },
  durationTime:  { fontSize: 48, fontWeight: '800', color: colors.primary, lineHeight: 52 },
  durationLabel: { fontSize: 14, color: colors.muted, marginTop: 4 },
  durationMeta:  { fontSize: 13, color: colors.text, marginTop: 14, fontWeight: '500' },
  durationLast:  { fontSize: 11, color: colors.muted, marginTop: 4 },
});
