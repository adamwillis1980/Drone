import React, { useState, useCallback } from 'react';
import {
  View, Text, ScrollView, TextInput, TouchableOpacity,
  StyleSheet, Alert, Platform,
} from 'react-native';
import * as Clipboard from 'expo-clipboard';
import { useFocusEffect } from '@react-navigation/native';
import { SafeAreaView } from 'react-native-safe-area-context';
import { loadPlan, savePlan, loadSessions, saveSessions } from '../storage';
import DEFAULT_PLAN from '../data/defaultPlan';
import { colors } from '../theme';

const CLAUDE_PROMPT = `Generate a workout plan in the following JSON format. Output ONLY valid JSON, no other text.

{
  "planName": "My Plan Name",
  "planId": "plan_001",
  "days": [
    {
      "id": "day_1",
      "name": "Day 1 — Upper Push",
      "30min": [
        {
          "exercise": "Push-ups",
          "sets": 3,
          "targetReps": 12,
          "targetWeight": 0,
          "unit": "bw",
          "notes": "Optional coaching note"
        }
      ],
      "45min": [
        {
          "exercise": "Push-ups",
          "sets": 4,
          "targetReps": 15,
          "targetWeight": 0,
          "unit": "bw"
        }
      ]
    }
  ]
}

Rules:
- unit must be "kg" for weighted or "bw" for bodyweight
- targetWeight is 0 for bodyweight exercises
- Every day must have both "30min" and "45min" arrays
- notes is optional`;

export default function PlansScreen() {
  const [plan, setPlan]         = useState(null);
  const [jsonInput, setJsonInput] = useState('');
  const [statusMsg, setStatusMsg] = useState(null); // { type: 'success'|'error', text }

  useFocusEffect(
    useCallback(() => {
      let active = true;
      loadPlan().then(p => { if (active) setPlan(p || DEFAULT_PLAN); });
      return () => { active = false; };
    }, [])
  );

  function showStatus(type, text) {
    setStatusMsg({ type, text });
    if (type === 'success') setTimeout(() => setStatusMsg(null), 3000);
  }

  async function handleImport() {
    if (!jsonInput.trim()) {
      showStatus('error', 'Paste a JSON workout plan first.');
      return;
    }
    try {
      const parsed = JSON.parse(jsonInput.trim());
      if (!parsed.planName || !parsed.planId || !Array.isArray(parsed.days)) {
        throw new Error('Missing required fields: planName, planId, days');
      }
      for (const day of parsed.days) {
        if (!day.id || !day.name || !Array.isArray(day['30min']) || !Array.isArray(day['45min'])) {
          throw new Error(`Day "${day.name || day.id}" needs id, name, 30min array, 45min array`);
        }
      }
      await savePlan(parsed);
      setPlan(parsed);
      setJsonInput('');
      showStatus('success', `Imported "${parsed.planName}" — ${parsed.days.length} days!`);
    } catch (e) {
      showStatus('error', `Invalid JSON: ${e.message}`);
    }
  }

  async function handleClearHistory() {
    Alert.alert(
      'Clear All History?',
      'All workout logs will be permanently deleted.',
      [
        { text: 'Cancel', style: 'cancel' },
        {
          text: 'Delete',
          style: 'destructive',
          onPress: async () => {
            await saveSessions([]);
            showStatus('success', 'History cleared.');
          },
        },
      ]
    );
  }

  async function handleResetToDefault() {
    Alert.alert(
      'Reset to Default Plan?',
      'This will replace your current plan with the placeholder plan.',
      [
        { text: 'Cancel', style: 'cancel' },
        {
          text: 'Reset',
          style: 'destructive',
          onPress: async () => {
            await savePlan(DEFAULT_PLAN);
            setPlan(DEFAULT_PLAN);
            showStatus('success', 'Reset to default plan.');
          },
        },
      ]
    );
  }

  async function handleCopyPrompt() {
    await Clipboard.setStringAsync(CLAUDE_PROMPT);
    showStatus('success', 'Prompt copied! Open Claude and paste it.');
  }

  return (
    <SafeAreaView style={s.container} edges={['bottom']}>
      <ScrollView contentContainerStyle={s.content} keyboardShouldPersistTaps="handled">

        {/* Current Plan */}
        {plan && (
          <View style={s.card}>
            <Text style={s.sectionLabel}>Current Plan</Text>
            <Text style={s.planName}>{plan.planName}</Text>
            <Text style={s.planMeta}>{plan.days.length} workout days</Text>
            <View style={{ marginTop: 12 }}>
              {plan.days.map((d, i) => (
                <View key={d.id} style={[s.dayRow, i === plan.days.length - 1 && { borderBottomWidth: 0 }]}>
                  <Text style={s.dayRowName}>{d.name}</Text>
                  <Text style={s.dayRowCounts}>
                    {d['30min']?.length || 0} / {d['45min']?.length || 0} ex
                  </Text>
                </View>
              ))}
            </View>
          </View>
        )}

        {/* Claude Prompt */}
        <View style={s.card}>
          <Text style={s.sectionLabel}>Ask Claude for a Plan</Text>
          <Text style={s.instructions}>
            Copy this prompt, open Claude, paste it in, and describe the workout plan you want.
            Then paste Claude's JSON output below.
          </Text>
          <View style={s.promptBox}>
            <Text style={s.promptText}>{CLAUDE_PROMPT}</Text>
          </View>
          <TouchableOpacity style={s.outlineBtn} onPress={handleCopyPrompt} activeOpacity={0.7}>
            <Text style={s.outlineBtnText}>Copy Prompt to Clipboard</Text>
          </TouchableOpacity>
        </View>

        {/* Import */}
        <View style={s.card}>
          <Text style={s.sectionLabel}>Import Plan</Text>
          <Text style={s.instructions}>Paste Claude's JSON output here, then tap Import.</Text>
          <TextInput
            style={s.jsonInput}
            value={jsonInput}
            onChangeText={setJsonInput}
            placeholder={'{"planName":"...","planId":"...","days":[...]}'}
            placeholderTextColor={colors.muted}
            multiline
            autoCapitalize="none"
            autoCorrect={false}
          />
          {statusMsg && (
            <View style={[s.statusMsg, statusMsg.type === 'error' ? s.statusError : s.statusSuccess]}>
              <Text style={statusMsg.type === 'error' ? s.statusErrorText : s.statusSuccessText}>
                {statusMsg.text}
              </Text>
            </View>
          )}
          <TouchableOpacity style={s.primaryBtn} onPress={handleImport} activeOpacity={0.8}>
            <Text style={s.primaryBtnText}>Import Plan</Text>
          </TouchableOpacity>
        </View>

        {/* Danger Zone */}
        <View style={[s.card, s.dangerCard]}>
          <Text style={[s.sectionLabel, { color: colors.danger }]}>Danger Zone</Text>
          <TouchableOpacity style={s.dangerBtn} onPress={handleClearHistory} activeOpacity={0.7}>
            <Text style={s.dangerBtnText}>Clear All Workout History</Text>
          </TouchableOpacity>
          <TouchableOpacity style={[s.dangerBtn, { marginTop: 8 }]} onPress={handleResetToDefault} activeOpacity={0.7}>
            <Text style={s.dangerBtnText}>Reset to Default Plan</Text>
          </TouchableOpacity>
        </View>

      </ScrollView>
    </SafeAreaView>
  );
}

const s = StyleSheet.create({
  container:   { flex: 1, backgroundColor: colors.bg },
  content:     { padding: 16, paddingBottom: 40 },
  card: {
    backgroundColor: colors.card,
    borderRadius: 12,
    padding: 16,
    marginBottom: 14,
    shadowColor: '#000',
    shadowOpacity: 0.07,
    shadowRadius: 4,
    shadowOffset: { width: 0, height: 1 },
    elevation: 2,
  },
  dangerCard:      { borderWidth: 1.5, borderColor: colors.dangerLight },
  sectionLabel:    { fontSize: 12, fontWeight: '700', color: colors.muted, textTransform: 'uppercase', letterSpacing: 0.6, marginBottom: 10 },
  planName:        { fontSize: 17, fontWeight: '700', color: colors.text, marginBottom: 4 },
  planMeta:        { fontSize: 13, color: colors.muted, marginBottom: 4 },
  dayRow:          { flexDirection: 'row', justifyContent: 'space-between', paddingVertical: 7, borderBottomWidth: 1, borderBottomColor: colors.border },
  dayRowName:      { fontSize: 13, fontWeight: '500', color: colors.text, flex: 1, marginRight: 8 },
  dayRowCounts:    { fontSize: 12, color: colors.muted },
  instructions:    { fontSize: 13, color: colors.muted, lineHeight: 18, marginBottom: 12 },
  promptBox:       { backgroundColor: colors.bg, borderRadius: 8, padding: 12, marginBottom: 10 },
  promptText:      { fontSize: 12, color: colors.text, fontFamily: Platform.OS === 'ios' ? 'Courier' : 'monospace', lineHeight: 18 },
  jsonInput: {
    borderWidth: 1.5,
    borderColor: colors.border,
    borderRadius: 8,
    padding: 10,
    fontSize: 13,
    color: colors.text,
    backgroundColor: colors.bg,
    minHeight: 100,
    textAlignVertical: 'top',
    fontFamily: Platform.OS === 'ios' ? 'Courier' : 'monospace',
    marginBottom: 10,
  },
  statusMsg:        { borderRadius: 8, padding: 10, marginBottom: 10 },
  statusSuccess:    { backgroundColor: colors.successLight },
  statusError:      { backgroundColor: colors.dangerLight },
  statusSuccessText: { color: colors.success, fontSize: 13, fontWeight: '500' },
  statusErrorText:   { color: colors.danger,  fontSize: 13, fontWeight: '500' },
  primaryBtn:       { backgroundColor: colors.primary, borderRadius: 10, padding: 14, alignItems: 'center' },
  primaryBtnText:   { fontSize: 16, fontWeight: '700', color: '#fff' },
  outlineBtn:       { borderWidth: 2, borderColor: colors.primary, borderRadius: 10, padding: 13, alignItems: 'center' },
  outlineBtnText:   { fontSize: 15, fontWeight: '600', color: colors.primary },
  dangerBtn:        { backgroundColor: colors.dangerLight, borderRadius: 10, padding: 13, alignItems: 'center' },
  dangerBtnText:    { fontSize: 15, fontWeight: '600', color: colors.danger },
});
