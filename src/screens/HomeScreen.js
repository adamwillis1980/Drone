import React, { useState, useCallback } from 'react';
import {
  View, Text, FlatList, TouchableOpacity, StyleSheet,
} from 'react-native';
import { useFocusEffect } from '@react-navigation/native';
import { SafeAreaView } from 'react-native-safe-area-context';
import { loadPlan, loadSessions, getLastSession, relativeDate } from '../storage';
import DEFAULT_PLAN from '../data/defaultPlan';
import { colors } from '../theme';

export default function HomeScreen({ navigation }) {
  const [plan, setPlan]         = useState(null);
  const [sessions, setSessions] = useState([]);

  useFocusEffect(
    useCallback(() => {
      let active = true;
      async function load() {
        const p = await loadPlan();
        const s = await loadSessions();
        if (active) {
          setPlan(p || DEFAULT_PLAN);
          setSessions(s);
        }
      }
      load();
      return () => { active = false; };
    }, [])
  );

  if (!plan) return null;

  const today = new Date().toLocaleDateString('en-GB', {
    weekday: 'long', day: 'numeric', month: 'long',
  });

  function renderDay({ item: day }) {
    const last30 = getLastSession(sessions, day.id, '30min');
    const last45 = getLastSession(sessions, day.id, '45min');
    const recent = [last30, last45]
      .filter(Boolean)
      .sort((a, b) => b.timestamp - a.timestamp)[0];
    const lastStr = recent ? 'Last: ' + relativeDate(recent.timestamp) : 'Not started yet';

    return (
      <TouchableOpacity
        style={s.dayCard}
        onPress={() => navigation.navigate('DaySelect', { day })}
        activeOpacity={0.7}
      >
        <View style={{ flex: 1 }}>
          <Text style={s.dayName}>{day.name}</Text>
          <Text style={s.dayMeta}>{lastStr}</Text>
        </View>
        <Text style={s.chevron}>›</Text>
      </TouchableOpacity>
    );
  }

  return (
    <SafeAreaView style={s.container} edges={['top']}>
      <View style={s.header}>
        <Text style={s.headerTitle}>WorkoutTrack</Text>
      </View>
      <FlatList
        data={plan.days}
        keyExtractor={d => d.id}
        renderItem={renderDay}
        ListHeaderComponent={
          <View style={s.listHeader}>
            <Text style={s.dateText}>{today}</Text>
            <Text style={s.planName}>{plan.planName}</Text>
          </View>
        }
        contentContainerStyle={{ padding: 16, paddingBottom: 32 }}
      />
    </SafeAreaView>
  );
}

const s = StyleSheet.create({
  container:   { flex: 1, backgroundColor: colors.bg },
  header:      { backgroundColor: colors.primary, paddingHorizontal: 20, paddingBottom: 14, paddingTop: 8 },
  headerTitle: { fontSize: 22, fontWeight: '700', color: '#fff' },
  listHeader:  { marginBottom: 16 },
  dateText:    { fontSize: 12, fontWeight: '700', color: colors.muted, textTransform: 'uppercase', letterSpacing: 0.6, marginBottom: 4 },
  planName:    { fontSize: 14, color: colors.muted },
  dayCard: {
    backgroundColor: colors.card,
    borderRadius: 12,
    padding: 16,
    marginBottom: 10,
    flexDirection: 'row',
    alignItems: 'center',
    shadowColor: '#000',
    shadowOpacity: 0.07,
    shadowRadius: 4,
    shadowOffset: { width: 0, height: 1 },
    elevation: 2,
  },
  dayName:  { fontSize: 16, fontWeight: '600', color: colors.text, marginBottom: 4 },
  dayMeta:  { fontSize: 12, color: colors.muted },
  chevron:  { fontSize: 26, color: colors.muted, marginLeft: 8 },
});
