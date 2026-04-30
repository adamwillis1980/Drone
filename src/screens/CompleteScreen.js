import React from 'react';
import {
  View, Text, ScrollView, TouchableOpacity, StyleSheet,
} from 'react-native';
import { SafeAreaView } from 'react-native-safe-area-context';
import { colors } from '../theme';

export default function CompleteScreen({ navigation, route }) {
  const { session } = route.params;
  const totalSets = session.exercises.reduce((n, ex) => n + ex.sets.length, 0);
  const doneSets  = session.exercises.reduce((n, ex) => n + ex.sets.filter(s => s.completed).length, 0);

  function goHome() {
    navigation.popToTop();
  }

  return (
    <SafeAreaView style={s.container} edges={['top', 'bottom']}>
      <ScrollView contentContainerStyle={s.content}>
        <View style={s.hero}>
          <Text style={s.emoji}>🎉</Text>
          <Text style={s.title}>Well Done!</Text>
          <Text style={s.sub}>{session.dayName} · {session.duration}</Text>
        </View>

        <View style={s.statsRow}>
          <View style={s.statCard}>
            <Text style={s.statValue}>{session.exercises.length}</Text>
            <Text style={s.statLabel}>Exercises</Text>
          </View>
          <View style={s.statCard}>
            <Text style={s.statValue}>{doneSets}</Text>
            <Text style={s.statLabel}>Sets Done</Text>
          </View>
          <View style={s.statCard}>
            <Text style={s.statValue}>{totalSets}</Text>
            <Text style={s.statLabel}>Total Sets</Text>
          </View>
        </View>

        <View style={s.summaryCard}>
          <Text style={s.sectionLabel}>Summary</Text>
          {session.exercises.map((ex, i) => {
            const setStr = ex.sets.map(set => {
              const w = ex.unit === 'bw' ? 'BW' : `${set.weight}kg`;
              return `${w}×${set.reps}`;
            }).join('  ');
            return (
              <View key={i} style={[s.exRow, i === session.exercises.length - 1 && { borderBottomWidth: 0 }]}>
                <Text style={s.exName}>{ex.exercise}</Text>
                <Text style={s.exSets}>{setStr}</Text>
              </View>
            );
          })}
        </View>

        <TouchableOpacity style={s.homeBtn} onPress={goHome} activeOpacity={0.8}>
          <Text style={s.homeBtnText}>Back to Home</Text>
        </TouchableOpacity>
      </ScrollView>
    </SafeAreaView>
  );
}

const s = StyleSheet.create({
  container:   { flex: 1, backgroundColor: colors.bg },
  content:     { padding: 20, paddingBottom: 40 },
  hero:        { alignItems: 'center', paddingVertical: 32 },
  emoji:       { fontSize: 64 },
  title:       { fontSize: 30, fontWeight: '800', color: colors.text, marginTop: 12, marginBottom: 6 },
  sub:         { fontSize: 15, color: colors.muted },
  statsRow:    { flexDirection: 'row', gap: 10, marginBottom: 16 },
  statCard: {
    flex: 1,
    backgroundColor: colors.card,
    borderRadius: 12,
    padding: 14,
    alignItems: 'center',
    shadowColor: '#000',
    shadowOpacity: 0.07,
    shadowRadius: 4,
    shadowOffset: { width: 0, height: 1 },
    elevation: 2,
  },
  statValue:    { fontSize: 26, fontWeight: '800', color: colors.primary },
  statLabel:    { fontSize: 11, color: colors.muted, marginTop: 3 },
  summaryCard: {
    backgroundColor: colors.card,
    borderRadius: 12,
    padding: 16,
    marginBottom: 16,
    shadowColor: '#000',
    shadowOpacity: 0.07,
    shadowRadius: 4,
    shadowOffset: { width: 0, height: 1 },
    elevation: 2,
  },
  sectionLabel: { fontSize: 12, fontWeight: '700', color: colors.muted, textTransform: 'uppercase', letterSpacing: 0.6, marginBottom: 10 },
  exRow:        { paddingVertical: 8, borderBottomWidth: 1, borderBottomColor: colors.border },
  exName:       { fontSize: 14, fontWeight: '600', color: colors.text, marginBottom: 3 },
  exSets:       { fontSize: 13, color: colors.muted },
  homeBtn:      { backgroundColor: colors.primary, borderRadius: 12, padding: 16, alignItems: 'center' },
  homeBtnText:  { fontSize: 17, fontWeight: '700', color: '#fff' },
});
